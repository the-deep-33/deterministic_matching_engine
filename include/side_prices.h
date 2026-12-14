#ifndef SIDE_PRICES_H
#define SIDE_PRICES_H

#include <array>
#include <cstddef>
#include "price.h"
#include "types.h"

class SidePrices
{
private:
    std::array<Price, 2> m_best_prices {};
    static constexpr std::size_t index(Side side) { return static_cast<std::size_t>(side); }
public:
    SidePrices(Price bid, Price ask)
    {
        m_best_prices[index(Side::Buy)]     = bid;
        m_best_prices[index(Side::Sell)]    = ask;
    }
    Price& operator[] (Side side)
    {
        return m_best_prices[index(side)];
    } 
    const Price& operator[] (Side side) const
    {
        return m_best_prices[index(side)];
    }

};

#endif