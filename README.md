# Deterministic matching engine

A limit order book and matching engine for one instrument, written in C++20. It takes new orders and cancels, matches them by price and then by time, and writes out everything that happened. The same input always gives the same output, byte for byte.

It also stops participants from trading with themselves, limits each one to 200 resting orders, ignores messages it has already seen, and keeps running when it's out of room: a full book only accepts orders that trade.

## Results

| | |
|---|---|
| Median | **23 ns** per message |
| p99 | **118 ns** |
| p99.9 | 225 ns |
| p99.99 | 340 ns |
| Correctness | 2 million random messages, identical output to two other engines |
| Allocations while running | **0** |

Measured on an HP EliteBook 840 G10 (i5-1345U), over 3 million made-up messages with about 140,000 orders in the book. This is the time inside the engine only, with no network and no output. The benchmark is in `bench/`, so you can run it yourself. Next comes a feed handler, to run it on real market data.

**On a public benchmark**, [flash1-dev/matching-engine-benchmark](https://github.com/flash1-dev/matching-engine-benchmark), the output is identical to theirs in all five scenarios. In the slowest one the engine handles **19.8 million messages per second**, and that includes handing the results to a second thread. `lcv3`, the fastest open-source engine on their list (October 2026), does 20.7 on the same laptop. Both threads ran on the same physical core (`--matcher-core 2 --drainer-core 3`).

The engine can't change an order and has no IOC, so the adapter builds both out of cancels and new orders. It's in `bench/challenge_adapter.cpp`, with the build command at the top.

## Why it's fast

The engine never searches for an order, and it never asks for memory while it runs.

**The order id is the address.** An id is 64 bits: 22 say which slot the order sits in, and 42 count how many times that slot has been reused (generation). A cancel goes straight to its order with a shift and a mask. The usual choice is a hash map from id to order, but that's a lookup on every cancel. The reuse count is there so that an old id never matches the newer order in the same slot. The price is a fixed limit of about 4 million live orders.

**The price is the index.** Every price from 1 to 100,000,000 ticks has its own place in one big array, so finding a price is a subtraction, where a `std::map` would walk down a tree. The one thing an array can't tell you is which price comes next when the best one runs out. A bitmap answers that: one bit per price, 64 bits to a word, and on top of it another layer that says which words aren't empty, five layers in total. In the worst case that's 9 words for 100 million prices, and when the next price is close by, the first word already has the answer.

**All the memory is taken at startup.** Slots, prices, bitmap and counters are allocated and touched before the first message. This is the expensive part: the engine takes about 900 MB, and most of that is prices nobody is using. I took that trade on purpose.

## How it's tested

- **75 small cases** with the exact expected output, one rule at a time.
- **Two reference engines.** They are slow and simple on purpose, and share no code with the fast one. A generator makes random messages, all three engines run them, and the outputs have to be identical. It starts from seven different prices, so that every layer of the bitmap gets used.
- **Repeated messages.** The same stream with extra copies of its lines has to give the same output.
- **A full book.** The real engine has room for 4 million orders, so no normal test ever fills it. One test builds the same engine with 255 slots and keeps it full.
- **Unit tests** for the slot map, bitmap, queues and price levels.

To check the tests themselves, bugs were put into the engine on purpose. Out of 11, the 75 cases caught 2 and the random messages caught 10. The last one was a slot that never came back, which nobody notices when there are 4 million of them. That's why the full book test exists, and it catches that one too.

## Build and run

You need Linux, CMake 3.24 and a C++20 compiler. The first build downloads GoogleTest.

```bash
git clone https://github.com/the-deep-33/deterministic_matching_engine
cd deterministic_matching_engine
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build
```

The engine reads messages from standard input, one per line:

```
<seq> <time> N <participant> <B or S> <price> <quantity>     new order
<seq> <time> C <participant> <seq of the order>              cancel
```

Participant 7 wants to buy 10 at 100, participant 8 sells him 4, and then 7 cancels the rest:

```bash
printf '1 1000 N 7 B 100 10\n2 1001 N 8 S 100 4\n3 1002 C 7 1\n' | ./build/engine
```

```
1 1000 ACK 7 1 B 100 10
1 1000 ADD 1 B 100 10
2 1001 ACK 8 2 S 100 4
2 1001 FILL 7 1 1 M 100 4 6
2 1001 FILL 8 2 1 T 100 4 0
2 1001 TRADE 1 1 100 4 S
3 1002 CANCELLED 7 1 6 USER
3 1002 REMOVE 1 6
```

To run the benchmark, 3 million messages, five times over:

```bash
g++ -std=c++20 -O3 -march=native -DNDEBUG -Iinclude bench/quick_bench.cpp -o quick_bench
taskset -c 2 ./quick_bench 3000000 5
```

## What it doesn't do

- **One instrument, limit orders only.** No market orders and no changing an order once it's in.
- **One huge order can take milliseconds.** An order that eats through thousands of others has to visit every one of them, and everybody behind it waits.
- **It doesn't notice a missing message.** If 5 is followed by 7, it carries on. Whatever sits in front of the engine has to catch that.
- **Nothing is saved.** After a crash, the book has to be rebuilt by running all the messages again.
- **The far end of the latency is still open.** Past p99.99 the times jump to a few microseconds and change from run to run. I suspect the laptop and not the engine, but I haven't proven that yet.