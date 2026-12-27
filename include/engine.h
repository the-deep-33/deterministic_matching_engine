#ifndef ENGINE_H
#define ENGINE_H

#include <iostream>
#include <cstdlib>
#include <cstdint>
#include <memory>
#include <limits>
#include "price_levels.h"
#include "slot_map.h"
#include "order.h"
#include "types.h"
#include "side_traits.h"
#include "messages.h"

template<std::uint32_t SlotBits, typename Sink, typename Queue>
class Engine
{
private:
    SlotMap<SlotBits>& m_slot_map;
    Sink& m_sink;
    PriceLevels<Queue> m_price_levels;
    std::int64_t m_next_trade{1};
    std::int64_t m_seq {-1};
    std::unique_ptr<std::uint8_t []> m_participants {std::make_unique<std::uint8_t []>(kMaxParticipants)}; // Number of orders per participant.

    template <typename T>
    bool would_trade(Price price) const
    {
        return T::atLeastAsGood(price, m_price_levels.template best<typename T::Opposite>());
    }

    template <typename T>
    void order_remove(Order& order, Slot order_slot)
    {
        if(m_participants[static_cast<std::size_t>(order.participant_id)] == 0)
        {
            std::cerr << "Trying to decrement the number of orders for participant " << order.participant_id << " whilst the participant has zero orders\n";
            std::abort();
        }
        --m_participants[static_cast<std::size_t>(order.participant_id)];
        m_price_levels.template remove<T>(order.price, order_slot);
        m_slot_map.release(order_slot);
    }

    template <typename T>
    void match(Slot slot, const NewOrder& new_order)
    {
        Order& order = m_slot_map.get(slot);
        const std::uint64_t order_id    = m_slot_map.packId(slot);
        while(order.remaining_qty.getQuantity() > 0 && would_trade<T>(order.price))
        {
            const Price best_price {m_price_levels.template best<typename T::Opposite>()};
            Slot cmp_order_slot = m_price_levels.front(best_price);
            Order& cmp_order = m_slot_map.get(cmp_order_slot);

            const std::uint64_t cmp_order_id = m_slot_map.packId(cmp_order_slot);
            if(order.participant_id == cmp_order.participant_id)
            {
                m_sink.cancelled(new_order.seq, new_order.timestamp, cmp_order.participant_id, cmp_order_id, 
                    cmp_order.remaining_qty.getQuantity(), CancelType::STP);
                m_sink.remove(new_order.seq, new_order.timestamp, cmp_order_id, cmp_order.remaining_qty.getQuantity());
                order_remove<typename T::Opposite>(cmp_order, cmp_order_slot);
                continue;
            }
            const Quantity trade_qty {(order.remaining_qty > cmp_order.remaining_qty) ? cmp_order.remaining_qty : order.remaining_qty};

            order.remaining_qty     -= trade_qty;
            cmp_order.remaining_qty -= trade_qty;
            m_sink.fill(new_order.seq, new_order.timestamp, cmp_order.participant_id, cmp_order_id, m_next_trade, 
                'M', cmp_order.price.getPrice(), trade_qty.getQuantity(), cmp_order.remaining_qty.getQuantity()
            );
            m_sink.fill(new_order.seq, new_order.timestamp, order.participant_id, order_id, m_next_trade, 
                'T', cmp_order.price.getPrice(), trade_qty.getQuantity(), order.remaining_qty.getQuantity()
            );
            m_sink.trade(new_order.seq, new_order.timestamp, m_next_trade, cmp_order_id, 
                        cmp_order.price.getPrice(), trade_qty.getQuantity(), order.getSide());
            ++m_next_trade;
            if(cmp_order.remaining_qty.getQuantity() == 0)
            {
                order_remove<typename T::Opposite>(cmp_order, cmp_order_slot);
            }
        }
        if(order.remaining_qty.getQuantity() == 0)
        {
            m_slot_map.release(slot);
        }
        else {
            m_price_levels.template append<T>(order.price, slot);
            m_sink.add(new_order.seq, new_order.timestamp, order_id, order.getSide(), 
                        order.price.getPrice(), order.remaining_qty.getQuantity());
            ++m_participants[static_cast<std::size_t>(order.participant_id)];
        }
    }
public:
    explicit Engine(SlotMap<SlotBits>& slot_map, Sink& sink, Price min_price, Price max_price) 
        : m_slot_map {slot_map}
        , m_sink {sink}
        , m_price_levels {Queue {slot_map}, min_price, max_price}
    {
        
    }
    void acceptOrder(const NewOrder& new_order)
    {
        if(new_order.seq <= m_seq) [[unlikely]]
        {
            return;
        }
        m_seq = new_order.seq;
        if(new_order.quantity <= 0 || new_order.quantity > std::numeric_limits<Quantity::Rep>::max())
        {
            m_sink.reject(new_order.seq, new_order.timestamp, new_order.participant, BadRequest::BAD_QTY);
            return;
        }
        if(new_order.price < m_price_levels.getMinPrice().getPrice() || new_order.price > m_price_levels.getMaxPrice().getPrice())
        {
            m_sink.reject(new_order.seq, new_order.timestamp, new_order.participant, BadRequest::BAD_PRICE);
            return;
        }
        if(new_order.participant < 0 || new_order.participant >= kMaxParticipants)
        {
            m_sink.reject(new_order.seq, new_order.timestamp, new_order.participant, BadRequest::BAD_PARTICIPANT);
            return;
        }
        std::uint8_t order_number = m_participants[static_cast<std::size_t>(new_order.participant)];
        if(order_number >= kMaxOrdersPerParticipant)
        {
            m_sink.reject(new_order.seq, new_order.timestamp, new_order.participant, BadRequest::TOO_MANY_ORDERS);
            return;
        }
        if(m_slot_map.oneMoreLeft() && new_order.side == Side::Buy && !would_trade<BuyTraits>(Price {static_cast<Price::Rep>(new_order.price)})) [[unlikely]]
        {
            m_sink.reject(new_order.seq, new_order.timestamp, new_order.participant, BadRequest::FULL_BOOK);
            return;
        }
        if(m_slot_map.oneMoreLeft() && new_order.side == Side::Sell && !would_trade<SellTraits>(Price {static_cast<Price::Rep>(new_order.price)})) [[unlikely]]
        {
            m_sink.reject(new_order.seq, new_order.timestamp, new_order.participant, BadRequest::FULL_BOOK);
            return;
        }

        Slot slot = m_slot_map.allocate();
        std::uint64_t order_id = m_slot_map.packId(slot);
        m_sink.ack(new_order.seq, new_order.timestamp, new_order.participant, order_id, new_order.side, new_order.price, new_order.quantity);
        Order& order            = m_slot_map.get(slot);
        order.remaining_qty     = Quantity {static_cast<Quantity::Rep>(new_order.quantity)};
        order.price             = Price {static_cast<Price::Rep>(new_order.price)};
        order.participant_id    = static_cast<std::int32_t>(new_order.participant);
        order.setSide(new_order.side);
        
        if(order.getSide() == Side::Buy)
        {
            match<BuyTraits>(slot, new_order);
        }
        else {
            match<SellTraits>(slot, new_order);
        }
    }
    void cancelOrder(const CancelOrder& cancel_order)
    {
        if(cancel_order.seq <= m_seq) [[unlikely]]
        {
            return;
        }
        m_seq = cancel_order.seq;
        if(cancel_order.participant < 0 || cancel_order.participant >= kMaxParticipants)
        {
            m_sink.reject(cancel_order.seq, cancel_order.timestamp, cancel_order.participant, BadRequest::BAD_PARTICIPANT);
            return;
        }
        LookupResult res = m_slot_map.lookup(cancel_order.order_id);
        if(res.state == IdState::Gone)
        {
            m_sink.reject(cancel_order.seq, cancel_order.timestamp, cancel_order.participant, BadRequest::TOO_LATE);
            return;
        }
        if(res.state == IdState::NeverIssued)
        {
            m_sink.reject(cancel_order.seq, cancel_order.timestamp, cancel_order.participant, BadRequest::NOT_YOURS);
            return;
        }
        Slot order_slot = m_slot_map.getSlot(cancel_order.order_id);
        Order& order = m_slot_map.get(order_slot);
        if(order.participant_id != cancel_order.participant)
        {
            m_sink.reject(cancel_order.seq, cancel_order.timestamp, cancel_order.participant, BadRequest::NOT_YOURS);
            return;
        }
        m_sink.cancelled(cancel_order.seq, cancel_order.timestamp, order.participant_id, 
            cancel_order.order_id, order.remaining_qty.getQuantity(), CancelType::User);
        m_sink.remove(cancel_order.seq, cancel_order.timestamp, 
            cancel_order.order_id, order.remaining_qty.getQuantity());
        if(order.getSide() == Side::Buy)
        {
            order_remove<BuyTraits>(order, order_slot);
        }
        else {
            order_remove<SellTraits>(order, order_slot);
        }
    }

    // This function is only used for testing in full_book_test.cpp file
    template <typename T> 
    Price best() const
    {
        return m_price_levels.template best<T>();
    }
};

static_assert(kMaxOrdersPerParticipant <= std::numeric_limits<std::uint8_t>::max());

#endif