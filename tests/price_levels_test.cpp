#include <gtest/gtest.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <type_traits>
#include <vector>
#include "linked_queue.h"
#include "price_levels.h"
#include "side_traits.h"
#include "slot_map.h"

namespace
{
constexpr std::uint32_t kBits = 8;
using Map = SlotMap<kBits>;
using Queue = LinkedQueue<kBits>;
using Levels = PriceLevels<Queue>;

static_assert(!std::is_move_constructible_v<Levels>);
static_assert(!std::is_move_assignable_v<Levels>);
static_assert(std::is_copy_constructible_v<Queue>);

constexpr Price::Rep kMin = 1'000;
constexpr Price::Rep kMax = 10'999;
constexpr Price::Rep kRandomMin = 1'000;
constexpr Price::Rep kRandomMax = 3'999;
constexpr Price::Rep kNoBids = 0;
constexpr Price::Rep kNoAsks = std::numeric_limits<Price::Rep>::max();

class PriceLevelsTest : public ::testing::Test
{
protected:
    Map map;
    Levels levels {Queue {map}, Price {kMin}, Price {kMax}};

    void TearDown() override
    {
        levels.checkInvariants();
    }

    Slot bid(Price::Rep price)
    {
        Slot slot = map.allocate();
        levels.append<BuyTraits>(Price {price}, slot);
        return slot;
    }
    Slot ask(Price::Rep price)
    {
        Slot slot = map.allocate();
        levels.append<SellTraits>(Price {price}, slot);
        return slot;
    }
    void removeBid(Price::Rep price, Slot slot)
    {
        levels.remove<BuyTraits>(Price {price}, slot);
        map.release(slot);
    }
    void removeAsk(Price::Rep price, Slot slot)
    {
        levels.remove<SellTraits>(Price {price}, slot);
        map.release(slot);
    }
    Price::Rep bestBid() const { return levels.best<BuyTraits>().getPrice(); }
    Price::Rep bestAsk() const { return levels.best<SellTraits>().getPrice(); }

    std::vector<Slot> walk(Price::Rep price) const
    {
        std::vector<Slot> slots;
        for (Slot s = levels.front(Price {price}); s != kNoSlot && slots.size() <= (std::size_t{1} << kBits); s = map.get(s).order_next)
            slots.push_back(s);
        return slots;
    }
};

using PriceLevelsDeathTest = PriceLevelsTest;
}

TEST(PriceLevelsConstructDeathTest, MinBelowOne)
{
    Map map;
    EXPECT_DEATH(Levels(Queue {map}, Price {0}, Price {10}), "Invalid arguments");
}

TEST(PriceLevelsConstructDeathTest, MaxBelowMin)
{
    Map map;
    EXPECT_DEATH(Levels(Queue {map}, Price {10}, Price {9}), "Invalid arguments");
}

TEST(PriceLevelsConstructDeathTest, MaxIsTheAskSentinel)
{
    Map map;
    EXPECT_DEATH(Levels(Queue {map}, Price {1}, Price {kNoAsks}), "Invalid arguments");
}

TEST(PriceLevelsConstruct, SingleLevelBook)
{
    Map map;
    Levels levels {Queue {map}, Price {5}, Price {5}};
    Slot a = map.allocate();

    levels.append<BuyTraits>(Price {5}, a);
    EXPECT_EQ(levels.best<BuyTraits>().getPrice(), 5);
    EXPECT_EQ(levels.front(Price {5}), a);

    levels.remove<BuyTraits>(Price {5}, a);
    map.release(a);
    EXPECT_EQ(levels.best<BuyTraits>().getPrice(), kNoBids);
    EXPECT_TRUE(levels.empty(Price {5}));
    levels.checkInvariants();
}

TEST_F(PriceLevelsTest, FreshBookHasSentinels)
{
    EXPECT_EQ(bestBid(), kNoBids);
    EXPECT_EQ(bestAsk(), kNoAsks);
    EXPECT_TRUE(levels.empty(Price {kMin}));
    EXPECT_TRUE(levels.empty(Price {kMax}));
}

TEST_F(PriceLevelsTest, SidesEmptiedAgainReturnToSentinels)
{
    Slot b = bid(5'000);
    Slot a = ask(5'010);
    removeBid(5'000, b);
    EXPECT_EQ(bestBid(), kNoBids);
    EXPECT_EQ(bestAsk(), 5'010);
    removeAsk(5'010, a);
    EXPECT_EQ(bestAsk(), kNoAsks);
}

TEST_F(PriceLevelsTest, FrontAtMinAndMax)
{
    Slot b = bid(kMin);
    Slot a = ask(kMax);
    EXPECT_EQ(levels.front(Price {kMin}), b);
    EXPECT_EQ(levels.front(Price {kMax}), a);
    EXPECT_EQ(bestBid(), kMin);
    EXPECT_EQ(bestAsk(), kMax);
}

TEST_F(PriceLevelsTest, FrontAtAdjacentPrices)
{
    Slot low = bid(5'000);
    Slot high = bid(5'001);
    EXPECT_EQ(levels.front(Price {5'000}), low);
    EXPECT_EQ(levels.front(Price {5'001}), high);
}

TEST_F(PriceLevelsDeathTest, FrontOfEmptyLevel)
{
    EXPECT_DEATH(levels.front(Price {5'000}), "head is empty");
}

TEST_F(PriceLevelsDeathTest, PriceBelowMin)
{
    Slot s = map.allocate();
    EXPECT_DEATH(levels.front(Price {kMin - 1}), "Invalid price");
    EXPECT_DEATH(levels.empty(Price {kMin - 1}), "Invalid price");
    EXPECT_DEATH(levels.append<BuyTraits>(Price {kMin - 1}, s), "Invalid price");
    EXPECT_DEATH(levels.remove<BuyTraits>(Price {kMin - 1}, s), "Invalid price");
}

TEST_F(PriceLevelsDeathTest, PriceAboveMax)
{
    Slot s = map.allocate();
    EXPECT_DEATH(levels.front(Price {kMax + 1}), "Invalid price");
    EXPECT_DEATH(levels.empty(Price {kMax + 1}), "Invalid price");
    EXPECT_DEATH(levels.append<SellTraits>(Price {kMax + 1}, s), "Invalid price");
    EXPECT_DEATH(levels.remove<SellTraits>(Price {kMax + 1}, s), "Invalid price");
}

TEST_F(PriceLevelsDeathTest, BidAtOrAboveBestAsk)
{
    ask(5'010);
    EXPECT_DEATH(bid(5'020), "would cross");
    EXPECT_DEATH(bid(5'010), "would cross");
}

TEST_F(PriceLevelsDeathTest, AskAtOrBelowBestBid)
{
    bid(5'010);
    EXPECT_DEATH(ask(5'000), "would cross");
    EXPECT_DEATH(ask(5'010), "would cross");
}

TEST_F(PriceLevelsDeathTest, RemoveBidAsAsk)
{
    Slot b = bid(5'000);
    EXPECT_DEATH(removeAsk(5'000, b), "wrong side");
}

TEST_F(PriceLevelsDeathTest, RemoveAskAsBid)
{
    Slot a = ask(5'010);
    EXPECT_DEATH(removeBid(5'010, a), "wrong side");
}

TEST_F(PriceLevelsTest, AppendOpensLevelAndSetsBest)
{
    Slot b = bid(5'000);
    EXPECT_EQ(bestBid(), 5'000);
    EXPECT_FALSE(levels.empty(Price {5'000}));
    EXPECT_EQ(levels.front(Price {5'000}), b);
}

TEST_F(PriceLevelsTest, BetterBidMovesBestWorseBidDoesNot)
{
    bid(5'000);
    bid(5'005);
    EXPECT_EQ(bestBid(), 5'005);
    bid(4'990);
    EXPECT_EQ(bestBid(), 5'005);
}

TEST_F(PriceLevelsTest, BetterAskMovesBestWorseAskDoesNot)
{
    ask(6'000);
    ask(5'995);
    EXPECT_EQ(bestAsk(), 5'995);
    ask(6'010);
    EXPECT_EQ(bestAsk(), 5'995);
}

TEST_F(PriceLevelsTest, AppendToOccupiedLevelGoesBehind)
{
    Slot first = bid(5'000);
    Slot second = bid(5'000);
    EXPECT_EQ(bestBid(), 5'000);
    EXPECT_EQ(walk(5'000), (std::vector<Slot> {first, second}));
}

TEST_F(PriceLevelsTest, SidesDoNotLeak)
{
    ask(5'100);
    bid(5'000);
    EXPECT_EQ(bestAsk(), 5'100);
    bid(5'050);
    EXPECT_EQ(bestAsk(), 5'100);
    ask(5'060);
    EXPECT_EQ(bestBid(), 5'050);
}

TEST_F(PriceLevelsTest, EmptyingNonBestLevelKeepsBest)
{
    bid(5'000);
    Slot worse = bid(4'990);
    removeBid(4'990, worse);
    EXPECT_EQ(bestBid(), 5'000);
    EXPECT_TRUE(levels.empty(Price {4'990}));
}

TEST_F(PriceLevelsTest, EmptyingBestBidMovesDown)
{
    Slot best = bid(5'000);
    bid(4'990);
    removeBid(5'000, best);
    EXPECT_EQ(bestBid(), 4'990);
}

TEST_F(PriceLevelsTest, EmptyingBestAskMovesUp)
{
    Slot best = ask(5'000);
    ask(5'010);
    removeAsk(5'000, best);
    EXPECT_EQ(bestAsk(), 5'010);
}

// Indices 5,000 and 100 sit under different layer-1 words (each covers 4,096 levels)
TEST_F(PriceLevelsTest, BestBidSearchCrossesLayers)
{
    Slot best = bid(6'000);
    bid(1'100);
    removeBid(6'000, best);
    EXPECT_EQ(bestBid(), 1'100);
}

// Indices 5,500 and 9,500 sit under different layer-1 words
TEST_F(PriceLevelsTest, BestAskSearchCrossesLayers)
{
    Slot best = ask(6'500);
    ask(10'500);
    removeAsk(6'500, best);
    EXPECT_EQ(bestAsk(), 10'500);
}

TEST_F(PriceLevelsTest, LastBidGivesSentinel)
{
    ask(5'100);
    Slot only = bid(5'000);
    removeBid(5'000, only);
    EXPECT_EQ(bestBid(), kNoBids);
    EXPECT_EQ(bestAsk(), 5'100);
}

TEST_F(PriceLevelsTest, LastAskGivesSentinel)
{
    bid(5'000);
    Slot only = ask(5'100);
    removeAsk(5'100, only);
    EXPECT_EQ(bestAsk(), kNoAsks);
    EXPECT_EQ(bestBid(), 5'000);
}

TEST_F(PriceLevelsTest, RemovingHeadOfBestLevelKeepsBest)
{
    Slot first = bid(5'000);
    Slot second = bid(5'000);
    removeBid(5'000, first);
    EXPECT_EQ(bestBid(), 5'000);
    EXPECT_EQ(levels.front(Price {5'000}), second);
}

TEST_F(PriceLevelsTest, BidSearchIgnoresAskJustAbove)
{
    Slot best = bid(5'000);
    bid(4'000);
    ask(5'001);
    removeBid(5'000, best);
    EXPECT_EQ(bestBid(), 4'000);
    EXPECT_EQ(bestAsk(), 5'001);
}

TEST_F(PriceLevelsTest, AskSearchIgnoresBidJustBelow)
{
    Slot best = ask(5'001);
    ask(6'000);
    bid(5'000);
    removeAsk(5'001, best);
    EXPECT_EQ(bestAsk(), 6'000);
    EXPECT_EQ(bestBid(), 5'000);
}

TEST_F(PriceLevelsTest, LevelRefilledAfterEmptying)
{
    Slot old = bid(5'000);
    removeBid(5'000, old);
    EXPECT_EQ(bestBid(), kNoBids);
    Slot fresh = bid(5'000);
    EXPECT_EQ(bestBid(), 5'000);
    EXPECT_EQ(levels.front(Price {5'000}), fresh);
}

TEST_F(PriceLevelsTest, EmptyFollowsTheLevel)
{
    EXPECT_TRUE(levels.empty(Price {5'000}));
    Slot b = bid(5'000);
    EXPECT_FALSE(levels.empty(Price {5'000}));
    EXPECT_TRUE(levels.empty(Price {5'001}));
    removeBid(5'000, b);
    EXPECT_TRUE(levels.empty(Price {5'000}));
}

namespace
{
struct Reference
{
    std::map<Price::Rep, std::deque<Slot>> bids;
    std::map<Price::Rep, std::deque<Slot>> asks;

    Price::Rep bestBid() const { return bids.empty() ? kNoBids : bids.rbegin()->first; }
    Price::Rep bestAsk() const { return asks.empty() ? kNoAsks : asks.begin()->first; }
};

struct Counters
{
    std::size_t deepest_queue {0};
    std::size_t best_emptied {0};
    std::size_t crossings {0};
    std::size_t map_full {0};
};

constexpr int kSteps = 20'000;
constexpr int kSweepEvery = 5;

void runAgainstReference(std::uint32_t seed)
{
    Map map;
    Levels levels {Queue {map}, Price {kRandomMin}, Price {kRandomMax}};
    Reference ref;
    Counters counters;

    std::mt19937 rng {seed};
    std::bernoulli_distribution doAppend {0.55};
    std::bernoulli_distribution isBuy {0.5};
    std::bernoulli_distribution farPrice {0.05};
    std::bernoulli_distribution exactEdge {0.2};
    std::uniform_int_distribution<Price::Rep> drift {-2, 2};
    std::uniform_int_distribution<Price::Rep> nearOffset {1, 20};
    std::uniform_int_distribution<Price::Rep> anyPrice {kRandomMin, kRandomMax};

    Price::Rep mid = (kRandomMin + kRandomMax) / 2;

    // Takes one order out of both books and frees its slot
    auto removeOrder = [&](bool buy, Price::Rep price, std::size_t pos)
    {
        auto& side = buy ? ref.bids : ref.asks;
        auto& queue = side.at(price);
        Slot slot = queue[pos];
        Price::Rep best_before = buy ? ref.bestBid() : ref.bestAsk();
        queue.erase(queue.begin() + static_cast<std::ptrdiff_t>(pos));
        if (queue.empty())
        {
            side.erase(price);
            if (price == best_before)
                ++counters.best_emptied;
        }
        if (buy)
            levels.remove<BuyTraits>(Price {price}, slot);
        else
            levels.remove<SellTraits>(Price {price}, slot);
        map.release(slot);
    };

    for (int step = 0; step < kSteps; ++step)
    {
        SCOPED_TRACE("step " + std::to_string(step));
        mid = std::clamp(mid + drift(rng), kRandomMin, kRandomMax);
        Price::Rep touched = 0;

        if (doAppend(rng))
        {
            bool buy = isBuy(rng);
            Price::Rep price;
            if (farPrice(rng))
                price = exactEdge(rng) ? (buy ? kRandomMin : kRandomMax) : anyPrice(rng);
            else
                price = std::clamp(buy ? mid - nearOffset(rng) : mid + nearOffset(rng), kRandomMin, kRandomMax);

            bool crosses = buy ? price >= ref.bestAsk() : price <= ref.bestBid();
            if (crosses)
            {
                // Pretend it traded: the front order at the opposite best leaves, the incoming never rests
                ++counters.crossings;
                touched = buy ? ref.bestAsk() : ref.bestBid();
                removeOrder(!buy, touched, 0);
            }
            else if (map.full())
            {
                ++counters.map_full;
                continue;
            }
            else
            {
                Slot slot = map.allocate();
                if (buy)
                    levels.append<BuyTraits>(Price {price}, slot);
                else
                    levels.append<SellTraits>(Price {price}, slot);
                (buy ? ref.bids : ref.asks)[price].push_back(slot);
                touched = price;
            }
        }
        else
        {
            bool buy = isBuy(rng);
            if ((buy ? ref.bids : ref.asks).empty())
                buy = !buy;
            auto& side = buy ? ref.bids : ref.asks;
            if (side.empty())
                continue;
            std::uniform_int_distribution<std::size_t> anyLevel {0, side.size() - 1};
            auto it = std::next(side.begin(), static_cast<std::ptrdiff_t>(anyLevel(rng)));
            std::uniform_int_distribution<std::size_t> anyPos {0, it->second.size() - 1};
            touched = it->first;
            removeOrder(buy, touched, anyPos(rng));
        }

        ASSERT_EQ(levels.best<BuyTraits>().getPrice(), ref.bestBid());
        ASSERT_EQ(levels.best<SellTraits>().getPrice(), ref.bestAsk());

        bool touched_in_ref = ref.bids.contains(touched) || ref.asks.contains(touched);
        ASSERT_EQ(levels.empty(Price {touched}), !touched_in_ref) << "empty() at touched price " << touched;

        for (const auto* side : {&ref.bids, &ref.asks})
        {
            for (const auto& [price, queue] : *side)
            {
                std::vector<Slot> real;
                for (Slot s = levels.front(Price {price}); s != kNoSlot && real.size() <= queue.size(); s = map.get(s).order_next)
                    real.push_back(s);
                ASSERT_EQ(real, std::vector<Slot>(queue.begin(), queue.end())) << "queue at price " << price;
                counters.deepest_queue = std::max(counters.deepest_queue, queue.size());
            }
        }

        if (step % kSweepEvery == 0)
        {
            levels.checkInvariants();
            for (Price::Rep p = kRandomMin; p <= kRandomMax; ++p)
            {
                bool in_ref = ref.bids.contains(p) || ref.asks.contains(p);
                ASSERT_EQ(levels.empty(Price {p}), !in_ref) << "empty() at price " << p;
            }
        }
    }

    std::cout << "seed " << seed
              << ": deepest queue " << counters.deepest_queue
              << ", best level emptied " << counters.best_emptied
              << ", crossings " << counters.crossings
              << ", map full " << counters.map_full << "\n";
}
}

TEST(PriceLevelsRandom, AgainstReferenceSeed1)
{
    runAgainstReference(1);
}

TEST(PriceLevelsRandom, AgainstReferenceSeed2)
{
    runAgainstReference(2);
}