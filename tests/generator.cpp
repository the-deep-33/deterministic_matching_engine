#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <vector>
#include <numbers>
#include "types.h"

// Few participants on purpose: they keep meeting their own orders and hitting the order cap.
// Their numbers are spread out on purpose too: 65'536 turns into 0 if it's ever cut to 16 bits.
constexpr std::int64_t kParticipants[]     = {0, 1, 65'536, 500'000, kMaxParticipants - 1};
constexpr std::int64_t kFurthestPassive    = 20;    // ticks from the current price
constexpr std::int64_t kLargestPassive     = 10;    // max quantity so to speak

// Every stream starts at one of these and stays around it. Price p is bit p - 1 in the bitmap (at layer zero).
// Each of the middle ones makes the search for the next price go through one more layer,
// and not in the first word of that layer, where a wrong index could still be right by luck.
constexpr std::int64_t kStartPrices[]      = {
    30,
    1'000,
    64 * 100 + 1,           // layer 1
    64 * 64 * 100 + 1,      // layer 2
    64 * 64 * 64 * 100 + 1, // layer 3
    64 * 64 * 64 * 64 + 1,  // layer 4, which has only one word
    kMaxPriceTicks - 30
};

// The book fills up and drains again in waves, by changing how many messages are cancels.
constexpr double kWaveLength               = 8'000; // messages from one low point to the next
constexpr double kFewestCancels            = 5;     // % of messages, while the book fills up
constexpr double kMostCancels              = 90;    // % of messages, while it drains

constexpr double kBroken                   = 3;     // % of all messages
constexpr double kAtTheLimits              = 0.3;   // % of all messages: valid, but the largest or smallest allowed
constexpr double kAggressive               = 6;     // % of the normal new orders, the rest are passive
constexpr double kCancelTwice              = 3;     // % of cancels that leave the order in the list

struct SentOrder
{
    std::int64_t order_seq;
    std::int64_t participant;
};

class Generator
{
private:
    std::mt19937_64 m_rng;
    std::int64_t m_largest_aggressive;
    std::int64_t m_seq {0};
    std::int64_t m_time {0};
    std::int64_t m_price;
    // Orders we can still pick for a cancel. Some are filled or were rejected, and we don't know which.
    std::vector<SentOrder> m_sent;

    // Not std::uniform_int_distribution, because its results differ between standard libraries.
    std::int64_t random(std::int64_t from, std::int64_t to)
    {
        return from + static_cast<std::int64_t>(m_rng() % static_cast<std::uint64_t>(to - from + 1));
    }
    bool chance(double percent)
    {
        return static_cast<double>(random(0, 999'999)) < percent * 10'000;
    }
    template <std::size_t N>
    std::int64_t oneOf(const std::int64_t (&values)[N])
    {
        return values[random(0, static_cast<std::int64_t>(N) - 1)];
    }

    void printOrder(std::int64_t participant, bool buy, std::int64_t price, std::int64_t quantity)
    {
        std::cout << m_seq << ' ' << m_time << " N " << participant << ' ' << (buy ? 'B' : 'S')
                  << ' ' << price << ' ' << quantity << '\n';
        m_sent.push_back({m_seq, participant});
    }
    void printCancel(std::int64_t participant, std::int64_t order_seq)
    {
        std::cout << m_seq << ' ' << m_time << " C " << participant << ' ' << order_seq << '\n';
    }

    void passive()
    {
        const bool buy              = chance(50);
        const std::int64_t distance = random(1, kFurthestPassive);
        printOrder(oneOf(kParticipants), buy, buy ? m_price - distance : m_price + distance,
                   random(1, kLargestPassive));
    }

    // Contrary to the name, this function doesn't guarantee
    // that an order is aggressive. It generates a price past the
    // middle one and prays for the best.
    void aggressive()
    {
        const bool buy              = chance(50);
        const std::int64_t distance = random(1, kFurthestPassive);
        printOrder(oneOf(kParticipants), buy, buy ? m_price + distance : m_price - distance,
                   random(1, m_largest_aggressive));
    }

    void cancel()
    {
        const std::size_t index = static_cast<std::size_t>(random(0, static_cast<std::int64_t>(m_sent.size()) - 1));
        const SentOrder order   = m_sent[index];
        printCancel(order.participant, order.order_seq);
        if(!chance(kCancelTwice))
        {
            m_sent.erase(m_sent.begin() + static_cast<std::ptrdiff_t>(index));
        }
    }

    void atTheLimits()
    {
        const bool buy = chance(50);
        printOrder(oneOf({0, kMaxParticipants - 1}), buy, buy ? kMinPriceTicks : kMaxPriceTicks,
                   oneOf({1, std::numeric_limits<std::int32_t>::max()}));
    }

    // Something is wrong with each of these. The ones with k32Bits look fine if they're cut down to
    // 32 bits before they're checked.
    void broken()
    {
        constexpr std::int64_t k32Bits   = std::int64_t {1} << 32;
        constexpr std::int64_t kTooLarge = std::int64_t {std::numeric_limits<std::int32_t>::max()} + 1;
        const std::int64_t participant   = oneOf(kParticipants);
        const std::int64_t bad_participant = oneOf({-1, kMaxParticipants, k32Bits + participant});
        const bool buy                   = chance(50);
        const std::int64_t price         = buy ? m_price - 1 : m_price + 1;

        switch(random(1, 6))
        {
        case 1: printOrder(participant, buy, price, oneOf({0, -5, kTooLarge, k32Bits + 5})); break;
        case 2: printOrder(participant, buy, oneOf({0, -1, std::int64_t {kMaxPriceTicks} + 1, k32Bits + price}), 5); break;
        case 3: printOrder(bad_participant, buy, price, 5); break;
        case 4: // cancel from a participant that can't exist
            printCancel(bad_participant, m_sent.empty() ? 1 : m_sent.back().order_seq);
            break;
        case 5: // cancel of an order that was never sent
            printCancel(participant, m_seq + random(0, 100));
            break;
        case 6: // cancel of somebody else's order, which may already be gone
            if(m_sent.empty()) { printCancel(participant, m_seq); break; }
            else
            {
                const SentOrder order = m_sent[static_cast<std::size_t>(random(0, static_cast<std::int64_t>(m_sent.size()) - 1))];
                std::int64_t somebody_else = participant;
                while(somebody_else == order.participant) { somebody_else = oneOf(kParticipants); }
                printCancel(somebody_else, order.order_seq);
            }
            break;
        }
    }

public:
    Generator(std::uint64_t seed, std::int64_t largest_aggressive)
        : m_rng {seed}
        , m_largest_aggressive {largest_aggressive}
        , m_price {kStartPrices[seed % std::size(kStartPrices)]}
    {
    }

    void next()
    {
        ++m_seq;
        m_time += random(0, 3);
        if(chance(10)) { m_price += chance(50) ? 1 : -1; }

        // 0 at the start of a wave, 1 in the middle, 0 again at the end
        const double wave    = (1 - std::cos(2 * std::numbers::pi * static_cast<double>(m_seq) / kWaveLength)) / 2;
        const double cancels = kFewestCancels + (kMostCancels - kFewestCancels) * wave;

        if(chance(kBroken))                          { broken(); }
        else if(chance(kAtTheLimits))                { atTheLimits(); }
        else if(chance(cancels) && !m_sent.empty())  { cancel(); }
        else if(chance(kAggressive))                 { aggressive(); }
        else                                         { passive(); }
    }
};

int main(int argc, char** argv)
{
    const long long messages           = argc > 2 ? std::atoll(argv[1]) : 0;
    const long long largest_aggressive = argc > 3 ? std::atoll(argv[3]) : 100;
    if(messages <= 0 || largest_aggressive <= 0)
    {
        std::cerr << "Usage: generator <messages> <seed> [largest aggressive quantity]\n";
        return 1;
    }

    std::ios::sync_with_stdio(false);
    Generator generator {std::strtoull(argv[2], nullptr, 10), largest_aggressive};
    for(long long i = 0; i < messages; ++i)
    {
        generator.next();
    }
}
