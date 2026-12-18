#ifndef SIDE_TRAITS_H
#define SIDE_TRAITS_H

#include "price.h"
#include "types.h"

struct SellTraits;

struct BuyTraits
{
    using Opposite = SellTraits;

    static constexpr Side kSide {Side::Buy};

    static bool atLeastAsGood(const Price incoming_price, const Price comp_price)
    {
        return incoming_price >= comp_price;
    } 
};

struct SellTraits
{
    using Opposite = BuyTraits;

    static constexpr Side kSide {Side::Sell};

    static bool atLeastAsGood(const Price incoming_price, const Price comp_price)
    {
        return incoming_price <= comp_price;
    } 
};

#endif