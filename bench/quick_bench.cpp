// Quick latency check: times every message on its own and prints the percentiles.
// From the root of the repo:
//   g++ -std=c++20 -O3 -march=native -DNDEBUG -Iinclude bench/quick_bench.cpp -o quick_bench
//   taskset -c 2 ./quick_bench [messages] [runs] [file]
// With a file name, every time from the last run is written to it in ns, one per line.
// The last row keeps every message's fastest time over all the runs. An interrupt hits a different
// message each time, so it drops out; a message that is slow because of the engine stays slow.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>
#include <x86intrin.h>
#include "empty_sink.h"
#include "engine.h"
#include "linked_queue.h"
#include "messages.h"
#include "slot_map.h"
#include "types.h"

constexpr std::size_t kRestingOrders = 150'000; // put in the book before the clock starts
constexpr std::int64_t kTraders      = 50'000;

struct Message
{
    enum class Kind { New, Cancel } kind;
    NewOrder new_order;
    CancelOrder cancel;
};

// Used only while building the messages: remembers which orders are still in the book,
// so that every cancel hits a real order.
struct TrackingSink : EmptySink
{
    std::uint64_t last_id {};
    std::size_t trades {};
    std::size_t rejects {};
    std::unordered_map<std::uint64_t, std::int64_t> live; // order id -> participant

    void ack(std::int64_t, std::int64_t, std::int64_t participant, std::uint64_t order, Side, std::int64_t, std::int64_t)
    {
        last_id     = order;
        live[order] = participant;
    }
    void fill(std::int64_t, std::int64_t, std::int64_t, std::uint64_t order,
              std::int64_t, char, std::int64_t, std::int64_t, std::int64_t remaining)
    {
        if(remaining == 0) live.erase(order);
    }
    void trade(std::int64_t, std::int64_t, std::int64_t, std::uint64_t, std::int64_t, std::int64_t, Side) { ++trades; }
    void reject(std::int64_t, std::int64_t, std::int64_t, BadRequest) { ++rejects; }
    void remove(std::int64_t, std::int64_t, std::uint64_t order, std::int64_t) { live.erase(order); }
};

template <typename Sink>
struct Market
{
    SlotMap<kSlotBits> slot_map;
    Engine<kSlotBits, Sink, LinkedQueue<kSlotBits>> engine;

    explicit Market(Sink& sink) : engine {slot_map, sink, Price {1}, Price {static_cast<Price::Rep>(kMaxPriceTicks)}} {}
};

template <typename Sink>
[[gnu::noinline]] void send(Market<Sink>& market, const Message& message)
{
    if(message.kind == Message::Kind::New) market.engine.acceptOrder(message.new_order);
    else                                   market.engine.cancelOrder(message.cancel);
}

// Made-up order flow, not real market data. Cancels speed up or slow down so that the book
// stays around kRestingOrders, and the real mix is printed at the end.
std::vector<Message> buildMessages(std::size_t count)
{
    std::mt19937_64 rng {42};
    std::uniform_real_distribution<double> chance {0, 1};
    std::geometric_distribution<std::int64_t> near_best {0.08};
    std::exponential_distribution<double> far_away {1.0 / 60'000};

    TrackingSink sink;
    auto market = std::make_unique<Market<TrackingSink>>(sink);
    std::vector<Message> messages;
    std::vector<std::uint64_t> ids;
    messages.reserve(kRestingOrders + count);
    std::int64_t mid = 9'000'000;
    std::size_t cancelled {}, traded {};

    for(std::size_t i = 0; i < kRestingOrders + count; ++i)
    {
        const bool filling_book = i < kRestingOrders;
        const auto seq          = static_cast<std::int64_t>(i + 1);
        const double roll       = filling_book ? 1 : chance(rng);
        const double cancels    = sink.live.size() > kRestingOrders ? 0.55 : 0.35;
        if(i == kRestingOrders) std::printf("orders in the book: %zu at the start, ", sink.live.size());
        if(!filling_book && chance(rng) < 0.1) mid += (rng() & 1) ? 1 : -1;

        Message message {};
        if(roll < cancels)
        {
            // Mostly recent orders get cancelled, sometimes an old one
            std::uint64_t id;
            do
            {
                const std::size_t range = chance(rng) < 0.85 ? std::min<std::size_t>(ids.size(), 2000) : ids.size();
                id = ids[ids.size() - 1 - rng() % range];
            } while(!sink.live.contains(id));
            message.kind   = Message::Kind::Cancel;
            message.cancel = {seq, seq, sink.live[id], id};
        }
        else
        {
            const bool buy    = rng() & 1;
            const bool trades = !filling_book && roll < cancels + 0.05;
            const bool far    = chance(rng) < (filling_book ? 0.97 : 0.08);
            std::int64_t distance = 1 + (far ? static_cast<std::int64_t>(far_away(rng)) : near_best(rng));
            if(trades) distance = -1 - static_cast<std::int64_t>(rng() % 8);
            message.kind      = Message::Kind::New;
            message.new_order = {seq, seq, static_cast<std::int64_t>(rng() % kTraders),
                                 buy ? mid - distance : mid + distance,
                                 static_cast<std::int64_t>(1 + rng() % (trades ? 60 : 20)),
                                 buy ? Side::Buy : Side::Sell};
        }
        const std::size_t trades_before = sink.trades;
        send(*market, message);
        if(message.kind == Message::Kind::Cancel) ++cancelled;
        else if(sink.trades > trades_before)      ++traded;
        if(message.kind == Message::Kind::New) ids.push_back(sink.last_id);
        messages.push_back(message);
    }
    std::printf("%zu at the end\n", sink.live.size());
    const auto percent = [&](std::size_t part) { return 100.0 * static_cast<double>(part) / static_cast<double>(count); };
    std::printf("%zu messages: %.0f%% orders that only rest, %.0f%% orders that trade, %.0f%% cancels, %zu rejects\n",
                count, percent(count - cancelled - traded), percent(traded), percent(cancelled), sink.rejects);
    return messages;
}

// Reads the CPU's cycle counter. The fences keep the timed work between the two reads.
inline std::uint64_t cycles()
{
    _mm_lfence();
    const std::uint64_t now = __rdtsc();
    _mm_lfence();
    return now;
}

double cyclesPerNs()
{
    using Clock = std::chrono::steady_clock;
    const auto start       = Clock::now();
    const std::uint64_t c0 = cycles();
    while(Clock::now() - start < std::chrono::milliseconds(300)) {}
    const std::uint64_t c1 = cycles();
    return static_cast<double>(c1 - c0) / std::chrono::duration<double, std::nano>(Clock::now() - start).count();
}

double percentile(const std::vector<std::uint64_t>& sorted, double p)
{
    const auto index = static_cast<std::size_t>(p / 100 * static_cast<double>(sorted.size()));
    return static_cast<double>(sorted[std::min(index, sorted.size() - 1)]);
}

int main(int argc, char** argv)
{
    const std::size_t count = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 3'000'000;
    const int runs          = argc > 2 ? std::atoi(argv[2]) : 5;
    if(count == 0 || runs <= 0) { std::fprintf(stderr, "usage: quick_bench [messages] [runs] [file]\n"); return 1; }

    const std::vector<Message> messages = buildMessages(count);
    const double per_ns = cyclesPerNs();

    // What timing nothing costs, so that it can be taken off every measurement
    std::vector<std::uint64_t> samples(count);
    for(auto& sample : samples) { const auto start = cycles(); sample = cycles() - start; }
    std::sort(samples.begin(), samples.end());
    const auto timer_cost = static_cast<std::uint64_t>(percentile(samples, 50));
    std::printf("reading the clock costs %.0f ns, already subtracted\n\n", static_cast<double>(timer_cost) / per_ns);

    std::printf("%5s %9s %9s %9s %9s %9s %11s   (ns)\n", "run", "median", "p99", "p99.9", "p99.99", "p99.999", "max");
    const auto print_row = [&](std::vector<std::uint64_t>& row)
    {
        std::sort(row.begin(), row.end());
        for(double p : {50.0, 99.0, 99.9, 99.99, 99.999}) std::printf(" %9.0f", percentile(row, p) / per_ns);
        std::printf(" %11.0f\n", static_cast<double>(row.back()) / per_ns);
    };
    std::vector<std::uint64_t> fastest(count, UINT64_MAX);
    for(int run = 1; run <= runs; ++run)
    {
        EmptySink sink;
        auto market = std::make_unique<Market<EmptySink>>(sink);
        for(std::size_t i = 0; i < kRestingOrders; ++i) send(*market, messages[i]);

        for(std::size_t i = 0; i < count; ++i)
        {
            const Message& message = messages[kRestingOrders + i];
            const auto start       = cycles();
            send(*market, message);
            const auto elapsed     = cycles() - start;
            samples[i] = elapsed > timer_cost ? elapsed - timer_cost : 0;
            fastest[i] = std::min(fastest[i], samples[i]);
        }
        std::printf("%5d", run);
        print_row(samples);
    }
    std::printf("%5s", "best");
    print_row(fastest);

    if(argc > 3)
    {
        std::FILE* file = std::fopen(argv[3], "w");
        if(!file) { std::perror(argv[3]); return 1; }
        for(const std::uint64_t sample : samples) std::fprintf(file, "%.1f\n", static_cast<double>(sample) / per_ns);
        std::fclose(file);
    }
}
