#ifndef SIDE_TRAITS_H
#define SIDE_TRAITS_H

#include "price.h"

struct BuyTraits
{
    template <typename Levels>
    static Price& ownBest(Levels& levels)
    {
        return levels.m_best_bid;
    }
    template <typename Levels>
    static Price& oppositeBest(Levels& levels)
    {
        return levels.m_best_ask;
    }
    template <typename Levels>
    static Price searchOwnBest(const Levels& levels)
    {
        return levels.searchBestBid();
    }
    template <typename Levels>
    static Price searchOppositeBest(const Levels& levels)
    {
        return levels.searchBestAsk();
    }
    static bool atLeastAsGood(const Price incoming_price, const Price comp_price)
    {
        return incoming_price >= comp_price;
    } 
};

struct SellTraits
{
    template <typename Levels>
    static Price& ownBest(Levels& levels)
    {
        return levels.m_best_ask;
    }
    template <typename Levels>
    static Price& oppositeBest(Levels& levels)
    {
        return levels.m_best_bid;
    }
    template <typename Levels>
    static Price searchOwnBest(const Levels& levels)
    {
        return levels.searchBestAsk();
    }
    template <typename Levels>
    static Price searchOppositeBest(const Levels& levels)
    {
        return levels.searchBestBid();
    }
    static bool atLeastAsGood(const Price incoming_price, const Price comp_price)
    {
        return incoming_price <= comp_price;
    } 
};

#endif