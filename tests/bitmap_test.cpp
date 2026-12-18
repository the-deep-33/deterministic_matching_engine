#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <iterator>
#include <random>
#include <set>
#include <vector>
#include "bitmap.h"

namespace
{
constexpr std::uint64_t kFullLevels = 100'000'000;
using FullBitmap = Bitmap<5>;

constexpr std::array<std::uint64_t, 4> kBlockSizes {64, 4'096, 262'144, 16'777'216};

template <std::uint32_t Layers>
std::uint64_t referenceUp(const std::set<std::uint64_t>& ref, std::uint64_t idx)
{
    auto it = ref.upper_bound(idx);
    return (it == ref.end()) ? Bitmap<Layers>::kNotFound : *it;
}

template <std::uint32_t Layers>
std::uint64_t referenceDown(const std::set<std::uint64_t>& ref, std::uint64_t idx)
{
    auto it = ref.lower_bound(idx);
    return (it == ref.begin()) ? Bitmap<Layers>::kNotFound : *std::prev(it);
}

// 0, the last index, and the first 64 multiples of each block size, each with its two neighbours
std::vector<std::uint64_t> edgeIndices(std::uint64_t levels)
{
    std::vector<std::uint64_t> edges {0, levels - 1};
    for (std::uint64_t block : kBlockSizes)
    {
        for (std::uint64_t k = 1; k <= 64 && k * block < levels; ++k)
        {
            for (std::uint64_t idx : {k * block - 1, k * block, k * block + 1})
            {
                if (idx < levels)
                {
                    edges.push_back(idx);
                }
            }
        }
    }
    return edges;
}

template <std::uint32_t Layers>
void expectSameContents(const Bitmap<Layers>& bitmap, const std::set<std::uint64_t>& ref)
{
    std::vector<std::uint64_t> listed;
    if (bitmap.searchDown(1) == 0)
    {
        listed.push_back(0);
    }
    std::uint64_t idx = bitmap.searchUp(0);
    while (idx != Bitmap<Layers>::kNotFound)
    {
        listed.push_back(idx);
        idx = bitmap.searchUp(idx);
    }
    const std::vector<std::uint64_t> expected(ref.begin(), ref.end());
    EXPECT_EQ(listed, expected);
}

template <std::uint32_t Layers>
void runAgainstReference(std::uint64_t levels, double setProbability, int steps, std::uint32_t seed)
{
    Bitmap<Layers> bitmap {levels};
    std::set<std::uint64_t> ref;
    const std::vector<std::uint64_t> edges = edgeIndices(levels);

    std::mt19937 rng {seed};
    std::uniform_int_distribution<std::uint64_t> anyIndex {0, levels - 1};
    std::uniform_int_distribution<std::size_t> anyEdge {0, edges.size() - 1};
    std::bernoulli_distribution useEdge {0.5};
    std::bernoulli_distribution doSet {setProbability};

    auto pickIndex = [&]() { return useEdge(rng) ? edges[anyEdge(rng)] : anyIndex(rng); };

    for (int step = 0; step < steps; ++step)
    {
        const std::uint64_t idx = pickIndex();
        if (doSet(rng))
        {
            bitmap.set(idx);
            ref.insert(idx);
        }
        else
        {
            bitmap.clear(idx);
            ref.erase(idx);
        }

        for (std::uint64_t from : {idx, pickIndex()})
        {
            ASSERT_EQ(bitmap.test(from), ref.contains(from))
                << "step " << step << ", test at " << from;
            ASSERT_EQ(bitmap.searchUp(from), referenceUp<Layers>(ref, from))
                << "step " << step << ", searchUp from " << from;
            ASSERT_EQ(bitmap.searchDown(from), referenceDown<Layers>(ref, from))
                << "step " << step << ", searchDown from " << from;
        }
    }
    expectSameContents(bitmap, ref);
}
}

TEST(BitmapDeathTest, ZeroLevels)
{
    EXPECT_DEATH({ Bitmap<1> bitmap {0}; }, "zero");
}

TEST(BitmapDeathTest, MoreLevelsThanTheLayersHold)
{
    EXPECT_DEATH({ Bitmap<2> bitmap {4'097}; }, "too small");
}

TEST(BitmapConstruct, ExactlyWhatTheLayersHold)
{
    Bitmap<2> bitmap {4'096};
    bitmap.set(4'095);
    EXPECT_EQ(bitmap.searchUp(0), 4'095u);
    EXPECT_EQ(bitmap.searchDown(4'095), Bitmap<2>::kNotFound);
}

TEST(BitmapConstruct, SingleLevel)
{
    Bitmap<1> bitmap {1};
    bitmap.set(0);
    EXPECT_EQ(bitmap.searchUp(0), Bitmap<1>::kNotFound);
    EXPECT_EQ(bitmap.searchDown(0), Bitmap<1>::kNotFound);
}

TEST(BitmapConstruct, MoreLayersThanNeeded)
{
    Bitmap<5> bitmap {10};
    bitmap.set(3);
    bitmap.set(8);
    EXPECT_EQ(bitmap.searchUp(3), 8u);
    EXPECT_EQ(bitmap.searchUp(8), Bitmap<5>::kNotFound);
    EXPECT_EQ(bitmap.searchDown(8), 3u);
    EXPECT_EQ(bitmap.searchDown(3), Bitmap<5>::kNotFound);
}

TEST(BitmapConstruct, FullPriceRange)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(kFullLevels - 1);
    EXPECT_EQ(bitmap.searchUp(0), kFullLevels - 1);
}

TEST(BitmapDeathTest, SearchUpPastTheEnd)
{
    Bitmap<2> bitmap {100};
    EXPECT_DEATH(bitmap.searchUp(100), "Index higher");
}

TEST(BitmapDeathTest, SearchDownPastTheEnd)
{
    Bitmap<2> bitmap {100};
    EXPECT_DEATH(bitmap.searchDown(100), "Index higher");
}

TEST(BitmapDeathTest, SetPastTheEnd)
{
    Bitmap<2> bitmap {100};
    EXPECT_DEATH(bitmap.set(100), "Index higher");
}

TEST(BitmapDeathTest, ClearPastTheEnd)
{
    Bitmap<2> bitmap {100};
    EXPECT_DEATH(bitmap.clear(100), "Index higher");
}

TEST(BitmapDeathTest, TestPastTheEnd)
{
    Bitmap<2> bitmap {100};
    EXPECT_DEATH(bitmap.test(100), "Index higher");
}

TEST(BitmapEdges, IndexZero)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(500);
    EXPECT_EQ(bitmap.searchDown(0), FullBitmap::kNotFound);

    bitmap.set(0);
    EXPECT_EQ(bitmap.searchDown(100), 0u);

    bitmap.clear(0);
    EXPECT_EQ(bitmap.searchDown(100), FullBitmap::kNotFound);
}

TEST(BitmapEdges, LastIndex)
{
    constexpr std::uint64_t kLast = kFullLevels - 1;
    FullBitmap bitmap {kFullLevels};
    bitmap.set(500);
    EXPECT_EQ(bitmap.searchUp(kLast), FullBitmap::kNotFound);

    bitmap.set(kLast);
    EXPECT_EQ(bitmap.searchUp(1'000), kLast);

    bitmap.clear(kLast);
    EXPECT_EQ(bitmap.searchUp(1'000), FullBitmap::kNotFound);
}

TEST(BitmapEdges, SearchUpFromTheTopBitOfAWord)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(64);
    EXPECT_EQ(bitmap.searchUp(63), 64u);

    bitmap.set(63);
    EXPECT_EQ(bitmap.searchUp(62), 63u);

    EXPECT_EQ(bitmap.searchUp(63), 64u);
}

TEST(BitmapEdges, SearchDownFromTheBottomBitOfAWord)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(63);
    EXPECT_EQ(bitmap.searchDown(64), 63u);

    bitmap.set(64);
    EXPECT_EQ(bitmap.searchDown(65), 64u);

    EXPECT_EQ(bitmap.searchDown(64), 63u);
}

TEST(BitmapSearch, EmptyFindsNothing)
{
    FullBitmap bitmap {kFullLevels};
    EXPECT_EQ(bitmap.searchUp(0), FullBitmap::kNotFound);
    EXPECT_EQ(bitmap.searchDown(kFullLevels - 1), FullBitmap::kNotFound);
}

// Searching from 10, the next set level at each distance is found by a different layer: 0 to 4
TEST(BitmapSearch, SearchUpStopsAtEveryLayer)
{
    const std::array<std::uint64_t, 5> answers {20, 100, 5'000, 300'000, 20'000'000};
    for (std::uint64_t answer : answers)
    {
        SCOPED_TRACE(answer);
        FullBitmap bitmap {kFullLevels};
        bitmap.set(5);
        bitmap.set(answer);
        EXPECT_EQ(bitmap.searchUp(10), answer);
    }
}

// The answer is 10, searched for from each distance, so a different layer finds it each time
TEST(BitmapSearch, SearchDownStopsAtEveryLayer)
{
    const std::array<std::uint64_t, 5> starts {20, 100, 5'000, 300'000, 20'000'000};
    for (std::uint64_t start : starts)
    {
        SCOPED_TRACE(start);
        FullBitmap bitmap {kFullLevels};
        bitmap.set(10);
        bitmap.set(start + 1);
        EXPECT_EQ(bitmap.searchDown(start), 10u);
    }
}

TEST(BitmapClear, LastBitInAWordClearsItsBlock)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(70);
    bitmap.set(5'000);
    bitmap.clear(70);
    EXPECT_EQ(bitmap.searchUp(10), 5'000u);
}

TEST(BitmapClear, OtherBitsInTheWordKeepItsBlock)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(70);
    bitmap.set(80);
    bitmap.clear(70);
    EXPECT_EQ(bitmap.searchUp(10), 80u);
}

TEST(BitmapClear, LastWordInA4096BlockClearsThatBlock)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(5'000);
    bitmap.set(300'000);
    bitmap.clear(5'000);
    EXPECT_EQ(bitmap.searchUp(10), 300'000u);
}

TEST(BitmapClear, OtherWordsInA4096BlockKeepThatBlock)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(5'000);
    bitmap.set(5'100);
    bitmap.clear(5'000);
    EXPECT_EQ(bitmap.searchUp(10), 5'100u);
}

TEST(BitmapRepeats, SettingTwiceThenClearingOnceLeavesItClear)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(70);
    bitmap.set(70);
    bitmap.clear(70);
    EXPECT_EQ(bitmap.searchUp(10), FullBitmap::kNotFound);
}

TEST(BitmapRepeats, ClearingAClearBitChangesNothing)
{
    FullBitmap bitmap {kFullLevels};
    bitmap.set(80);
    bitmap.clear(70);
    bitmap.clear(70);
    bitmap.clear(5'000);
    EXPECT_EQ(bitmap.searchUp(10), 80u);
}

TEST(BitmapRandom, SmallSparse)
{
    runAgainstReference<3>(5'000, 0.02, 200'000, 1);
}

TEST(BitmapRandom, SmallDense)
{
    runAgainstReference<3>(5'000, 0.7, 200'000, 2);
}

TEST(BitmapRandom, FullRangeSparse)
{
    runAgainstReference<5>(kFullLevels, 0.5, 100'000, 3);
}
