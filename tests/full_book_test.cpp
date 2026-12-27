#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>
#include "empty_sink.h"
#include "engine.h"
#include "linked_queue.h"
#include "messages.h"
#include "price.h"
#include "side_traits.h"
#include "slot_map.h"
#include "types.h"

// The real engine has 4 million slots, so no other test ever fills it up. This one has 255.

namespace
{
constexpr std::uint32_t kBits             = 8;                // the smallest one where somebody can get to 200 orders
constexpr int kFull                       = (1 << kBits) - 2; // slot 0 is never used (sentinel value for kNoSlot), and one always stays free
constexpr std::int64_t kMiddle            = 1'000;            // buys are mostly a bit below this price, sells a bit above
constexpr std::int64_t kParticipants      = 6;                // participants 0 to 5 send orders
constexpr int kMessages                   = 100'000;          // how many messages the test sends

// Counts the orders in the book from what comes out of the engine, without asking the slot map
struct CountingSink : EmptySink
{
    int resting {};
    int resting_of[kParticipants] {};
    std::uint64_t last_order {};
    std::int64_t last_participant {};
    std::optional<BadRequest> rejected;

    void ack(std::int64_t, std::int64_t, std::int64_t participant, std::uint64_t order,
             Side, std::int64_t, std::int64_t)
    {
        last_order       = order;
        last_participant = participant;
    }
    void reject(std::int64_t, std::int64_t, std::int64_t, BadRequest reason)
    {
        rejected = reason;
    }
    void add(std::int64_t, std::int64_t, std::uint64_t, Side, std::int64_t, std::int64_t)
    {
        ++resting;
        ++resting_of[last_participant];
    }
    // Cancelled by the owner or by self-trade prevention
    void cancelled(std::int64_t, std::int64_t, std::int64_t participant, std::uint64_t, std::int64_t, CancelType)
    {
        --resting;
        --resting_of[participant];
    }
    // 'M' is the order that was resting. The incoming one isn't in the book yet
    void fill(std::int64_t, std::int64_t, std::int64_t participant, std::uint64_t,
              std::int64_t, char role, std::int64_t, std::int64_t, std::int64_t remaining)
    {
        if(role == 'M' && remaining == 0)
        {
            --resting;
            --resting_of[participant];
        }
    }
};

struct SentOrder
{
    std::uint64_t id;
    std::int64_t participant;
};

TEST(FullBook, RandomOrders)
{
    SlotMap<kBits> slot_map;
    CountingSink sink;
    Engine<kBits, CountingSink, LinkedQueue<kBits>> engine {slot_map, sink, Price {1}, Price {2'000}};

    std::mt19937 rng {1};
    const auto random = [&](std::int64_t count) { return static_cast<std::int64_t>(rng()) % count; };

    std::vector<SentOrder> sent;
    int passive_when_full {};
    int aggressive_when_full {};
    int over_200 {};

    for(std::int64_t seq {1}; seq <= kMessages; ++seq)
    {
        sink.rejected.reset();

        // 30% cancels. The order may already be gone, that's fine
        if(!sent.empty() && random(100) < 30)
        {
            const auto index      = static_cast<std::size_t>(random(std::ssize(sent)));
            const SentOrder order = sent[index];
            sent[index]           = sent.back();
            sent.pop_back();
            engine.cancelOrder({seq, seq, order.participant, order.id});
            continue;
        }

        // Participant 0 sends most of the orders, so that he gets to 200.
        // From 1 on the wrong side of the middle to 38 away from it: a few trade, most only rest
        const std::int64_t participant = random(100) < 85 ? 0 : 1 + random(kParticipants - 1);
        const Side side                = random(2) == 0 ? Side::Buy : Side::Sell;
        const std::int64_t distance    = random(40) - 1;
        const std::int64_t price       = side == Side::Buy ? kMiddle - distance : kMiddle + distance;
        const std::int64_t quantity    = 1 + random(10);

        // What should happen?
        const bool full       = sink.resting == kFull;
        const bool aggressive = side == Side::Buy ? price >= engine.best<SellTraits>().getPrice()
                                                  : price <= engine.best<BuyTraits>().getPrice();
        std::optional<BadRequest> expected; // empty: it gets in
        if(sink.resting_of[participant] == kMaxOrdersPerParticipant) expected = BadRequest::TOO_MANY_ORDERS;
        else if(full && !aggressive)                                 expected = BadRequest::FULL_BOOK;

        engine.acceptOrder({seq, seq, participant, price, quantity, side});

        ASSERT_EQ(sink.rejected, expected) << "message " << seq << ", " << sink.resting << " orders in the book";
        ASSERT_LE(sink.resting, kFull) << "message " << seq << " took the slot that has to stay free";

        if(!expected) sent.push_back({sink.last_order, participant});
        if(expected == BadRequest::TOO_MANY_ORDERS) ++over_200;
        if(expected == BadRequest::FULL_BOOK)       ++passive_when_full;
        if(full && !expected)                       ++aggressive_when_full;
    }

    // If one of these is 0, the test passed without testing it
    EXPECT_GT(passive_when_full, 0);
    EXPECT_GT(aggressive_when_full, 0);
    EXPECT_GT(over_200, 0);
}
}
