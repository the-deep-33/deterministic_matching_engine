#ifndef MESSAGES_H
#define MESSAGES_H

#include <cstdint>
#include "types.h"

struct NewOrder
{
    std::int64_t seq {};
    std::int64_t timestamp {};
    std::int64_t participant {};
    std::int64_t price {};
    std::int64_t quantity {};
    Side side {};
};

struct CancelOrder
{
    std::int64_t seq {};
    std::int64_t timestamp {};
    std::int64_t participant {};
    std::uint64_t order_id {};
};

#endif