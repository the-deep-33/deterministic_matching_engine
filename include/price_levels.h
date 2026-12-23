#ifndef PRICE_LEVELS_H
#define PRICE_LEVELS_H

#include <iostream>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <memory>
#include "price.h"
#include "bitmap.h"
#include "side_prices.h"
#include "types.h"

template <typename Queue>
class PriceLevels
{
    using Level = Queue::Level;
private:
    std::uint64_t m_level_count;
    Bitmap<5> m_bitmap;
    Queue m_queue;
    std::unique_ptr<Level []> m_levels;
    SidePrices m_side_prices;
    Price m_min_price {};
    Price m_max_price {};
    static constexpr Price m_bid_sentinel {0};
    static constexpr Price m_ask_sentinel {std::numeric_limits<Price::Rep>::max()};

    static std::uint64_t levelCount(Price min_price, Price max_price)
    {
        if(min_price.getPrice() < 1 || max_price < min_price || max_price.getPrice() >= std::numeric_limits<Price::Rep>::max())
        {
            std::cerr << "Invalid arguments for min_price and/or max_price\n";
            std::abort();
        }
        return static_cast<std::uint64_t>(max_price.getPrice() - min_price.getPrice()) + 1;
    }
    Price searchBestBid() const
    {
        std::uint64_t prev_idx  = priceToIndex(m_side_prices[Side::Buy]);
        std::uint64_t new_idx   = m_bitmap.searchDown(prev_idx);
        if(new_idx == m_bitmap.kNotFound)
        {
            return m_bid_sentinel;
        }
        return indexToPrice(new_idx);
    }
    Price searchBestAsk() const
    {
        std::uint64_t prev_idx  = priceToIndex(m_side_prices[Side::Sell]);
        std::uint64_t new_idx   = m_bitmap.searchUp(prev_idx);
        if(new_idx == m_bitmap.kNotFound)
        {
            return m_ask_sentinel;
        }
        return indexToPrice(new_idx);
    }
    bool validIndex(std::uint64_t idx) const
    {
        return idx < m_level_count;
    }
    Price indexToPrice(std::uint64_t idx) const
    {
        if(!validIndex(idx)) [[unlikely]]
        {
            std::cerr << "Invalid index: " << idx << "\n";
            std::abort();
        }
        return Price {static_cast<Price::Rep>(idx) + m_min_price.getPrice()};
    }
    std::uint64_t priceToIndex(Price price) const
    {
        std::uint64_t idx = static_cast<std::uint64_t>(price.getPrice() - m_min_price.getPrice());
        if (!validIndex(idx)) [[unlikely]]
        {
            std::cerr << "Invalid price: " << price.getPrice() << "\n";
            std::abort();
        }
        return idx;
    }
    Level& levelAt(Price price)
    {
        return m_levels[priceToIndex(price)];
    }
    const Level& levelAt(Price price) const
    {
        return m_levels[priceToIndex(price)];
    }
    template <typename T>
    Price searchNextBest() const
    {
        if constexpr(T::kSide == Side::Buy)
        {
            return searchBestBid();
        }
        else return searchBestAsk();
    }

public:
    explicit PriceLevels(Queue queue, Price min_price, Price max_price)
        : m_level_count {levelCount(min_price, max_price)}
        , m_bitmap {m_level_count}
        , m_queue {queue}
        , m_levels {std::make_unique_for_overwrite<Level[]>(m_level_count)}
        , m_side_prices {m_bid_sentinel, m_ask_sentinel}
        , m_min_price {min_price}
        , m_max_price {max_price}
    { }

    PriceLevels(PriceLevels&& levels)       = delete;
    void operator=(PriceLevels&& levels)    = delete;

    template <typename T>
    Price best() const
    {
        return m_side_prices[T::kSide];
    }
    Slot front(Price price) const
    {
        const Level& level = levelAt(price);
        return m_queue.front(level);
    }
    template <typename T>
    void append(Price price, Slot slot)
    {
        // An order must never rest across the spread; matching should have consumed the other side first
        if(T::atLeastAsGood(price, m_side_prices[T::Opposite::kSide])) [[unlikely]]
        {
            std::cerr   << "Appending at " << price.getPrice() << " would cross the book, opposite best is "
                        << m_side_prices[T::Opposite::kSide].getPrice() << "\n";
            std::abort();
        }
        std::uint64_t idx = priceToIndex(price);
        Level& level = m_levels[idx];
        bool was_empty = m_queue.append(level, slot);
        if(was_empty)
        {
            m_bitmap.set(idx);
            if(T::atLeastAsGood(price, m_side_prices[T::kSide]))
            {
                m_side_prices[T::kSide] = price;
            }
        }
    }
    template <typename T>
    void remove(Price price, Slot slot)
    {
        if(T::atLeastAsGood(price, m_side_prices[T::Opposite::kSide])) [[unlikely]]
        {
            std::cerr   << "Removing at " << price.getPrice() << " with the wrong side, opposite best is "
                        << m_side_prices[T::Opposite::kSide].getPrice() << "\n";
            std::abort();
        }
        std::uint64_t idx = priceToIndex(price);
        Level& level = m_levels[idx];
        bool was_last = m_queue.remove(level, slot);
        if(was_last)
        {
            m_bitmap.clear(idx);
            if(price == m_side_prices[T::kSide])
            {
                Price new_best = searchNextBest<T>();
                m_side_prices[T::kSide] = new_best;
            }
        }
    }
    Price getMinPrice() const
    {
        return m_min_price;
    }
    Price getMaxPrice() const
    {
        return m_max_price;
    }

    // This here is a function made to check the 
    // internal state of the priceLevels at each level.
    void checkInvariants() const
    {
        for(std::uint64_t idx{0}; idx < m_level_count; ++idx)
        {
            bool bit = m_bitmap.test(idx);
            const Level& level = m_levels[idx];
            bool occupied = !m_queue.empty(level);
            Price price = indexToPrice(idx);
            if(bit != occupied)
            {
                std::cerr   << "Price " << price.getPrice() << ": " 
                            << (bit ? "bit set but level empty" : "level occupied but bit clear") 
                            << "\n";
                std::abort();
            }
            if(bit)
            {
                if(price > m_side_prices[Side::Buy] && price < m_side_prices[Side::Sell])
                {
                    std::cerr   << "Occupied price " << price.getPrice()
                                << " inside the spread: best bid " << m_side_prices[Side::Buy].getPrice()
                                << ", best ask " << m_side_prices[Side::Sell].getPrice() << "\n";
                    std::abort();
                }
            }
        }
        if(m_side_prices[Side::Buy] != m_bid_sentinel && !m_bitmap.test(priceToIndex(m_side_prices[Side::Buy])))
        {
            std::cerr << "Best bid " << m_side_prices[Side::Buy].getPrice() << " has no orders\n";
            std::abort();
        }
        if(m_side_prices[Side::Sell] != m_ask_sentinel && !m_bitmap.test(priceToIndex(m_side_prices[Side::Sell])))
        {
            std::cerr << "Best ask " << m_side_prices[Side::Sell].getPrice() << " has no orders\n";
            std::abort();
        }
    }
    // The version of checking whether a price level is empty which just returns a bool, 
    // can't use  front() because it simply aborts for an empty queue
    bool empty(Price price) const
    {
        std::uint64_t idx = priceToIndex(price);
        const Level& level = m_levels[idx];
        return m_queue.empty(level);
    }
};

#endif