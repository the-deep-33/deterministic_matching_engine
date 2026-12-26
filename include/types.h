#ifndef TYPES_H
#define TYPES_H

#include <cstdint>
#include <limits>

enum class Side: std::uint8_t {Buy, Sell};
using Slot = std::uint32_t;
inline constexpr std::uint32_t kNoSlot                  = 0; 
inline constexpr std::uint32_t kSlotBits                = 22;
inline constexpr std::uint32_t kGenerationBits          = 64 - kSlotBits;
inline constexpr std::uint32_t kTicksPerDollar          = 100;
inline constexpr std::uint32_t kMaxPriceDollars         = 1'000'000;
inline constexpr std::uint32_t kMaxPriceTicks           = kMaxPriceDollars * kTicksPerDollar;
inline constexpr std::uint32_t kMinPriceTicks           = 1;
inline constexpr std::uint32_t kMaxParticipants         = 1 << 20;
inline constexpr std::uint32_t kMaxOrdersPerParticipant = 200;

// These are used for the sinks
enum class BadRequest
{
    TOO_LATE,
    BAD_QTY,
    BAD_PRICE,
    BAD_PARTICIPANT,
    NOT_YOURS,
    TOO_MANY_ORDERS,
    FULL_BOOK,
};
enum class CancelType { User, STP, };

static_assert(kSlotBits >= 2, "the order header needs the generation, in_use and side to fit in 64 bits");

#endif