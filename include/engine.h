#ifndef ENGINE_H
#define ENGINE_H

#include <memory>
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
    std::unique_ptr<std::uint8_t []> m_participants {std::make_unique<std::uint8_t []>(kMaxParticipants)}; // Number of orders per participant
public:
    explicit Engine(SlotMap<SlotBits>& slot_map, Sink& sink, Price min_price, Price max_price) 
        : m_slot_map {slot_map}
        , m_sink {sink}
        , m_price_levels {Queue {slot_map}, min_price, max_price}
    {
        
    }
    void acceptOrder(const NewOrder& new_order)
    {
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
    }
};

#endif