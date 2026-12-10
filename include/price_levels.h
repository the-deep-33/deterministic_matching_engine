#ifndef PRICE_LEVELS_H
#define PRICE_LEVELS_H

#include <iostream>
#include <cstdlib>
#include <limits>
#include <memory>
#include "price.h"
#include "bitmap.h"

template <typename Level>
class PriceLevels
{
private:
    Bitmap<5> bitmap;
    std::unique_ptr<Level []> levels;
    Price m_min_price {};
    Price m_max_price {};
    static constexpr Price m_bid_sentinel {0};
    static constexpr Price m_ask_sentinel {std::numeric_limits<Price::Rep>::max()};
    Price m_best_bid {m_bid_sentinel};
    Price m_best_ask {m_ask_sentinel};

    friend struct BuyTraits;
    friend struct SellTraits;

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
        std::uint64_t prev_idx  = priceToIndex(m_best_bid);
        std::uint64_t new_idx   = bitmap.searchDown(prev_idx);
        if(new_idx == bitmap.kNotFound)
        {
            return m_bid_sentinel;
        }
        return indexToPrice(new_idx);
    }
    Price searchBestAsk() const
    {
        std::uint64_t prev_idx  = priceToIndex(m_best_ask);
        std::uint64_t new_idx   = bitmap.searchUp(prev_idx);
        if(new_idx == bitmap.kNotFound)
        {
            return m_ask_sentinel;
        }
        return indexToPrice(new_idx);
    }
    Price indexToPrice(std::uint64_t idx) const
    {
        return Price {static_cast<Price::Rep>(idx) + m_min_price.getPrice()};
    }
    std::uint64_t priceToIndex(Price price) const
    {
        return static_cast<std::uint64_t>(price.getPrice() - m_min_price.getPrice());
    }
public:

    explicit PriceLevels(Price min_price = Price{1}, Price max_price = Price{100'000'000})
        : bitmap {levelCount(min_price, max_price)}
        , levels {std::make_unique<Level[]>(levelCount(min_price, max_price))}
        , m_min_price {min_price}
        , m_max_price {max_price}
    { }
};

#endif