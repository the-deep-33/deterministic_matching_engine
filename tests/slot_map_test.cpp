#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>
#include "slot_map.h"

TEST(SlotMapAllocate, FreshMapHandsOutSlotsInOrder)
{
    SlotMap<2> map;
    EXPECT_EQ(map.allocate(), 1u);
    EXPECT_EQ(map.allocate(), 2u);
    EXPECT_FALSE(map.full());
    EXPECT_EQ(map.allocate(), 3u);
    EXPECT_TRUE(map.full());
}

TEST(SlotMapAllocate, LastInFirstOutCheck)
{
    SlotMap<2> map;
    map.allocate();
    map.allocate();
    map.allocate();

    map.release(2);
    map.release(1);
    map.release(3);

    EXPECT_EQ(map.allocate(), 3u);
    EXPECT_EQ(map.allocate(), 1u);
    EXPECT_EQ(map.allocate(), 2u);
}

TEST(SlotMapAllocate, ReleaseMakesFullMapUsableAgain)
{
    SlotMap<2> map;
    for (int i = 0; i < 3; ++i)
        map.allocate();
    ASSERT_TRUE(map.full());

    map.release(1);
    EXPECT_FALSE(map.full());
    EXPECT_EQ(map.allocate(), 1u);
    EXPECT_TRUE(map.full());
}

TEST(SlotMapDeathTest, AllocateWhenFull)
{
    SlotMap<2> map;
    for (int i = 0; i < 3; ++i)
        map.allocate();
    EXPECT_DEATH(map.allocate(), "full");
}

TEST(SlotMapDeathTest, DoubleRelease)
{
    SlotMap<2> map;
    std::uint32_t slot = map.allocate();
    map.release(slot);
    EXPECT_DEATH(map.release(slot), "vacant");
}

TEST(SlotMapDeathTest, ReleaseNeverAllocated)
{
    SlotMap<2> map;
    EXPECT_DEATH(map.release(2), "vacant");
}

TEST(SlotMapDeathTest, ReleaseOutOfRange)
{
    SlotMap<2> map;
    EXPECT_DEATH(map.release(4), "Invalid slot");
}

TEST(SlotMapDeathTest, ReleaseReservedSlot)
{
    SlotMap<2> map;
    EXPECT_DEATH(map.release(kNoSlot), "reserved");
}

TEST(SlotMapDeathTest, GetOutOfRange)
{
    SlotMap<2> map;
    const SlotMap<2>& const_map = map;
    EXPECT_DEATH(map.get(4), "max slot number");
    EXPECT_DEATH(const_map.get(4), "max slot number");
}

TEST(SlotMapDeathTest, GetReservedSlot)
{
    SlotMap<2> map;
    const SlotMap<2>& const_map = map;
    EXPECT_DEATH(map.get(kNoSlot), "reserved");
    EXPECT_DEATH(const_map.get(kNoSlot), "reserved");
}

TEST(SlotMapGet, LastSlotIsUsable)
{
    SlotMap<2> map;
    const SlotMap<2>& const_map = map;
    map.allocate();
    map.allocate();
    ASSERT_EQ(map.allocate(), 3u);
    EXPECT_TRUE(map.get(3).getInUse());
    EXPECT_TRUE(const_map.get(3).getInUse());
    map.release(3);
    EXPECT_EQ(map.allocate(), 3u);
}

TEST(SlotMapRelease, InUseFollowsAllocateAndRelease)
{
    SlotMap<2> map;
    EXPECT_FALSE(map.get(1).getInUse());

    std::uint32_t slot = map.allocate();
    EXPECT_TRUE(map.get(slot).getInUse());

    map.release(slot);
    EXPECT_FALSE(map.get(slot).getInUse());
}

TEST(SlotMapRelease, ReleasedSlotKeepsNothingFromItsOrder)
{
    SlotMap<2> map;
    std::uint32_t slot = map.allocate();

    Order& order = map.get(slot);
    order.setSide(Side::Sell);
    order.price = Price{6468347};
    order.remaining_qty = Quantity{7};
    order.participant_id = 42;
    order.order_prev = 1;
    order.order_next = 2;

    map.release(slot);

    const Order& freed = map.get(slot);
    EXPECT_EQ(freed.getSide(), Side::Buy);
    EXPECT_EQ(freed.price, Price{0});
    EXPECT_EQ(freed.remaining_qty, Quantity{0});
    EXPECT_EQ(freed.participant_id, 0);
    EXPECT_EQ(freed.order_prev, kNoSlot);
    EXPECT_EQ(freed.order_next, kNoSlot);
}

TEST(SlotMapRelease, GenerationGoesUpByOnePerRelease)
{
    SlotMap<2> map;
    std::uint32_t slot = map.allocate();
    EXPECT_EQ(map.get(slot).getGeneration(), 0u);

    for (std::uint64_t releases = 1; releases <= 3; ++releases)
    {
        map.release(slot);
        EXPECT_EQ(map.get(slot).getGeneration(), releases);

        ASSERT_EQ(map.allocate(), slot);
        EXPECT_EQ(map.get(slot).getGeneration(), releases);
    }
}

TEST(SlotMapRelease, OtherSlotsAreLeftAlone)
{
    SlotMap<2> map;
    std::uint32_t kept = map.allocate();
    std::uint32_t freed = map.allocate();
    map.get(kept).remaining_qty = Quantity{5};

    map.release(freed);

    EXPECT_TRUE(map.get(kept).getInUse());
    EXPECT_EQ(map.get(kept).getGeneration(), 0u);
    EXPECT_EQ(map.get(kept).remaining_qty, Quantity{5});
}

namespace
{
// Allocates slots 1 to 3, then frees and retakes slot 3 until it reaches the given generation
void fillAndAgeSlot3(SlotMap<2>& map, int generation)
{
    map.allocate();
    map.allocate();
    ASSERT_EQ(map.allocate(), 3u);
    for (int i = 0; i < generation; ++i)
    {
        map.release(3);
        ASSERT_EQ(map.allocate(), 3u);
    }
}

constexpr std::uint64_t kMaxId = std::numeric_limits<std::uint64_t>::max();
}

TEST(SlotMapPackId, GenerationAboveSlot)
{
    SlotMap<2> map;
    fillAndAgeSlot3(map, 4);
    EXPECT_EQ(map.packId(1), 1u);
    EXPECT_EQ(map.packId(2), 2u);
    EXPECT_EQ(map.packId(3), 19u);
}

TEST(SlotMapDeathTest, PackIdOfReleasedSlot)
{
    SlotMap<2> map;
    Slot slot = map.allocate();
    map.release(slot);
    EXPECT_DEATH(map.packId(slot), "not in use");
}

TEST(SlotMapSplitId, SmallMap)
{
    SlotMap<2> map;
    EXPECT_EQ(map.getSlot(19), 3u);
    EXPECT_EQ(map.getGeneration(19), 4u);
    EXPECT_EQ(map.getSlot(4), kNoSlot);
    EXPECT_EQ(map.getGeneration(4), 1u);
}

TEST(SlotMapSplitId, MaxIdUsesEveryBit)
{
    SlotMap<kSlotBits> map;
    EXPECT_EQ(map.getSlot(kMaxId), 4'194'303u);
    EXPECT_EQ(map.getGeneration(kMaxId), 4'398'046'511'103u);
}

TEST(SlotMapLookup, LiveOrdersGiveTheirSlot)
{
    SlotMap<2> map;
    fillAndAgeSlot3(map, 4);
    for (Slot slot : {1u, 2u, 3u})
    {
        SCOPED_TRACE(slot);
        LookupResult result = map.lookup(map.packId(slot));
        EXPECT_EQ(result.state, IdState::Live);
        EXPECT_EQ(result.slot, slot);
    }
}

TEST(SlotMapLookup, ReleasedOrderIsGone)
{
    SlotMap<2> map;
    Slot slot = map.allocate();
    std::uint64_t id = map.packId(slot);
    map.release(slot);
    EXPECT_EQ(map.lookup(id).state, IdState::Gone);
}

TEST(SlotMapLookup, OldIdStaysGoneAfterTheSlotIsReused)
{
    SlotMap<2> map;
    Slot slot = map.allocate();
    std::uint64_t old_id = map.packId(slot);
    map.release(slot);
    ASSERT_EQ(map.allocate(), slot);
    std::uint64_t new_id = map.packId(slot);

    EXPECT_NE(old_id, new_id);
    EXPECT_EQ(map.lookup(old_id).state, IdState::Gone);
    EXPECT_EQ(map.lookup(new_id).state, IdState::Live);
    EXPECT_EQ(map.lookup(new_id).slot, slot);
}

TEST(SlotMapLookup, NextIdOfAFreeSlotIsNotIssuedYet)
{
    SlotMap<2> map;
    EXPECT_EQ(map.lookup(1).state, IdState::NeverIssued);

    Slot slot = map.allocate();
    map.release(slot);
    EXPECT_EQ(map.lookup(5).state, IdState::NeverIssued);
}

TEST(SlotMapLookup, GenerationAheadOfTheSlot)
{
    SlotMap<2> map;
    map.allocate();
    EXPECT_EQ(map.lookup(5).state, IdState::NeverIssued);
    EXPECT_EQ(map.lookup(kMaxId).state, IdState::NeverIssued);
}

TEST(SlotMapLookup, SlotZeroWithAnyGeneration)
{
    SlotMap<2> map;
    EXPECT_EQ(map.lookup(kNoSlot).state, IdState::NeverIssued);
    EXPECT_EQ(map.lookup(4).state, IdState::NeverIssued);
}

TEST(SlotMapRandom, NeverHandsOutATakenSlot)
{
    constexpr std::size_t kSlots = 15;
    SlotMap<4> map;
    std::vector<bool> taken(kSlots + 1, false);
    std::vector<std::uint32_t> live;

    std::mt19937 rng {12345};
    std::bernoulli_distribution coin {0.5};

    for (int step = 0; step < 10000; ++step)
    {
        bool do_allocate = live.empty() || (!map.full() && coin(rng));
        if (do_allocate)
        {
            std::uint32_t slot = map.allocate();
            ASSERT_NE(slot, kNoSlot);
            ASSERT_LE(slot, kSlots);
            ASSERT_FALSE(taken[slot]) << "slot " << slot << " handed out twice, step " << step;
            taken[slot] = true;
            live.push_back(slot);
        }
        else
        {
            std::uniform_int_distribution<std::size_t> pick {0, live.size() - 1};
            std::size_t i = pick(rng);
            std::uint32_t slot = live[i];
            live[i] = live.back();
            live.pop_back();
            map.release(slot);
            taken[slot] = false;
        }
        ASSERT_EQ(map.full(), live.size() == kSlots) << "step " << step;
    }
}