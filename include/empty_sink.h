#ifndef EMPTY_SINK_H
#define EMPTY_SINK_H

#include <cstdint>
#include "types.h"

// Empty sink solely exists to benchmark the trading operations without writing the events anywhere.
class EmptySink
{
public:
    void fill(std::int64_t, std::int64_t, std::int64_t, std::uint64_t,
              std::int64_t, char, std::int64_t, std::int64_t, std::int64_t) {}

    void ack(std::int64_t, std::int64_t, std::int64_t, std::uint64_t,
             Side, std::int64_t, std::int64_t) {}

    void reject(std::int64_t, std::int64_t, std::int64_t, BadRequest) {}

    void trade(std::int64_t, std::int64_t, std::int64_t, std::uint64_t,
               std::int64_t, std::int64_t, Side) {}

    void add(std::int64_t, std::int64_t, std::uint64_t, Side,
             std::int64_t, std::int64_t) {}

    void cancelled(std::int64_t, std::int64_t, std::int64_t, std::uint64_t,
                   std::int64_t, CancelType) {}

    void remove(std::int64_t, std::int64_t, std::uint64_t, std::int64_t) {}
};

#endif