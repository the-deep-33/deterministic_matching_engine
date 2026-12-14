#include <gtest/gtest.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include "linked_queue.h"
#include "slot_map.h"

namespace
{
constexpr std::uint32_t kBits = 4;
constexpr std::size_t kMaxWalk = std::size_t{1} << kBits;
using Map = SlotMap<kBits>;
using Queue = LinkedQueue<kBits>;
using Level = Queue::Level;

std::vector<std::uint32_t> walkForward(const Map& map, const Level& level)
{
    std::vector<std::uint32_t> slots;
    for (std::uint32_t s = level.head; s != kNoSlot && slots.size() <= kMaxWalk; s = map.get(s).order_next)
        slots.push_back(s);
    return slots;
}

std::vector<std::uint32_t> walkBackward(const Map& map, const Level& level)
{
    std::vector<std::uint32_t> slots;
    for (std::uint32_t s = level.tail; s != kNoSlot && slots.size() <= kMaxWalk; s = map.get(s).order_prev)
        slots.push_back(s);
    std::reverse(slots.begin(), slots.end());
    return slots;
}

void expectHolds(const Map& map, const Level& level, const std::vector<std::uint32_t>& expected)
{
    EXPECT_EQ(walkForward(map, level), expected) << "walking order_next from head";
    EXPECT_EQ(walkBackward(map, level), expected) << "walking order_prev from tail";
    EXPECT_EQ(level.head == kNoSlot, level.tail == kNoSlot) << "head and tail disagree about empty";
}
}

TEST(LinkedQueueLevel, StartsEmpty)
{
    Map map;
    Queue queue {map};
    Level level;

    EXPECT_EQ(level.head, kNoSlot);
    EXPECT_EQ(level.tail, kNoSlot);
    EXPECT_TRUE(queue.empty(level));
}

TEST(LinkedQueueAppend, ToEmptyLevel)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();

    EXPECT_TRUE(queue.append(level, a));

    EXPECT_EQ(level.head, a);
    EXPECT_EQ(level.tail, a);
    EXPECT_EQ(map.get(a).order_prev, kNoSlot);
    EXPECT_EQ(map.get(a).order_next, kNoSlot);
    expectHolds(map, level, {a});
}

TEST(LinkedQueueAppend, ToTheEnd)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();

    EXPECT_TRUE(queue.append(level, a));
    EXPECT_FALSE(queue.append(level, b));
    expectHolds(map, level, {a, b});
    EXPECT_FALSE(queue.append(level, c));
    expectHolds(map, level, {a, b, c});

    EXPECT_EQ(level.head, a);
    EXPECT_EQ(level.tail, c);
    EXPECT_EQ(map.get(a).order_prev, kNoSlot);
    EXPECT_EQ(map.get(a).order_next, b);
    EXPECT_EQ(map.get(b).order_prev, a);
    EXPECT_EQ(map.get(b).order_next, c);
    EXPECT_EQ(map.get(c).order_prev, b);
    EXPECT_EQ(map.get(c).order_next, kNoSlot);
}

TEST(LinkedQueueFront, ReturnsHead)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    queue.append(level, a);
    queue.append(level, b);

    EXPECT_EQ(queue.front(level), a);
    queue.remove(level, a);
    EXPECT_EQ(queue.front(level), b);
}

TEST(LinkedQueueRemove, OnlyOrder)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    queue.append(level, a);

    EXPECT_TRUE(queue.remove(level, a));

    EXPECT_EQ(level.head, kNoSlot);
    EXPECT_EQ(level.tail, kNoSlot);
    expectHolds(map, level, {});
}

TEST(LinkedQueueRemove, Head)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();
    queue.append(level, a);
    queue.append(level, b);
    queue.append(level, c);

    EXPECT_FALSE(queue.remove(level, a));

    EXPECT_EQ(level.head, b);
    EXPECT_EQ(map.get(b).order_prev, kNoSlot);
    expectHolds(map, level, {b, c});
}

TEST(LinkedQueueRemove, Tail)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();
    queue.append(level, a);
    queue.append(level, b);
    queue.append(level, c);

    EXPECT_FALSE(queue.remove(level, c));

    EXPECT_EQ(level.tail, b);
    EXPECT_EQ(map.get(b).order_next, kNoSlot);
    expectHolds(map, level, {a, b});
}

TEST(LinkedQueueRemove, Middle)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();
    queue.append(level, a);
    queue.append(level, b);
    queue.append(level, c);

    EXPECT_FALSE(queue.remove(level, b));

    EXPECT_EQ(map.get(a).order_next, c);
    EXPECT_EQ(map.get(c).order_prev, a);
    expectHolds(map, level, {a, c});
}

TEST(LinkedQueueRemove, MiddleWithWrongLevelIsHarmless)
{
    Map map;
    Queue queue {map};
    Level x;
    Level y;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();
    std::uint32_t d = map.allocate();
    queue.append(x, a);
    queue.append(x, b);
    queue.append(x, c);
    queue.append(y, d);

    EXPECT_FALSE(queue.remove(y, b));

    expectHolds(map, x, {a, c});
    expectHolds(map, y, {d});
}

TEST(LinkedQueueEmpty, TrueAndFalse)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();

    EXPECT_TRUE(queue.empty(level));
    queue.append(level, a);
    EXPECT_FALSE(queue.empty(level));
    queue.remove(level, a);
    EXPECT_TRUE(queue.empty(level));
}

TEST(LinkedQueueDeathTest, AppendReleasedSlot)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    map.release(a);

    EXPECT_DEATH(queue.append(level, a), "in_use");
}

TEST(LinkedQueueDeathTest, FrontOfEmptyLevel)
{
    Map map;
    Queue queue {map};
    Level level;

    EXPECT_DEATH(queue.front(level), "head is empty");
}

TEST(LinkedQueueDeathTest, RemoveReleasedSlot)
{
    Map map;
    Queue queue {map};
    Level level;
    std::uint32_t a = map.allocate();
    map.release(a);

    EXPECT_DEATH(queue.remove(level, a), "not in use");
}

TEST(LinkedQueueDeathTest, RemoveHeadWithWrongLevel)
{
    Map map;
    Queue queue {map};
    Level x;
    Level y;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();
    queue.append(x, a);
    queue.append(x, b);
    queue.append(y, c);

    EXPECT_DEATH(queue.remove(y, a), "wrong level");
}

TEST(LinkedQueueDeathTest, RemoveTailWithWrongLevel)
{
    Map map;
    Queue queue {map};
    Level x;
    Level y;
    std::uint32_t a = map.allocate();
    std::uint32_t b = map.allocate();
    std::uint32_t c = map.allocate();
    queue.append(x, a);
    queue.append(x, b);
    queue.append(y, c);

    EXPECT_DEATH(queue.remove(y, b), "wrong level");
}

TEST(LinkedQueueDeathTest, RemoveOnlyOrderWithWrongLevel)
{
    Map map;
    Queue queue {map};
    Level x;
    Level y;
    std::uint32_t a = map.allocate();
    std::uint32_t c = map.allocate();
    queue.append(x, a);
    queue.append(y, c);

    EXPECT_DEATH(queue.remove(y, a), "wrong level");
}

TEST(LinkedQueueDeathTest, RemoveNeverAppendedSlot)
{
    Map map;
    Queue queue {map};
    Level y;
    std::uint32_t c = map.allocate();
    std::uint32_t d = map.allocate();
    queue.append(y, c);

    EXPECT_DEATH(queue.remove(y, d), "wrong level");
}

namespace
{
void runAgainstReference(std::size_t levelCount, int steps, std::uint32_t seed)
{
    Map map;
    Queue queue {map};
    std::vector<Level> levels(levelCount);
    std::vector<std::deque<std::uint32_t>> ref(levelCount);

    std::mt19937 rng {seed};
    std::uniform_int_distribution<std::size_t> anyLevel {0, levelCount - 1};
    std::bernoulli_distribution doAppend {0.5};

    for (int step = 0; step < steps; ++step)
    {
        SCOPED_TRACE("step " + std::to_string(step));
        std::size_t l = anyLevel(rng);

        bool append = !map.full() && (ref[l].empty() || doAppend(rng));
        if (!append && ref[l].empty())
            continue;

        if (append)
        {
            std::uint32_t slot = map.allocate();
            bool wasEmpty = ref[l].empty();
            ASSERT_EQ(queue.append(levels[l], slot), wasEmpty) << "append slot " << slot << " to level " << l;
            ref[l].push_back(slot);
        }
        else
        {
            std::uniform_int_distribution<std::size_t> anyPos {0, ref[l].size() - 1};
            std::size_t pos = anyPos(rng);
            std::uint32_t slot = ref[l][pos];
            ref[l].erase(ref[l].begin() + static_cast<std::ptrdiff_t>(pos));
            ASSERT_EQ(queue.remove(levels[l], slot), ref[l].empty())
                << "remove slot " << slot << " at position " << pos << " from level " << l;
            map.release(slot);
        }

        for (std::size_t i = 0; i < levelCount; ++i)
        {
            SCOPED_TRACE("level " + std::to_string(i));
            expectHolds(map, levels[i], std::vector<std::uint32_t>(ref[i].begin(), ref[i].end()));
            EXPECT_EQ(queue.empty(levels[i]), ref[i].empty());
        }
        if (::testing::Test::HasFailure())
            return;
    }
}
}

TEST(LinkedQueueRandom, OneLevel)
{
    runAgainstReference(1, 200'000, 1);
}

TEST(LinkedQueueRandom, FourLevels)
{
    runAgainstReference(4, 200'000, 2);
}
