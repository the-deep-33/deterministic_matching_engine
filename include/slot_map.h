#ifndef SLOT_MAP_H
#define SLOT_MAP_H

#include <string>
#include <cstdint>
#include <memory>
#include <iostream>
#include <string_view>
#include <cstdlib>
#include "order.h"
#include "types.h"

enum class IdState : std::uint8_t { Live, Gone, NeverIssued };
struct LookupResult
{
    IdState state;
    Slot slot {kNoSlot};
};

template <std::uint32_t SlotBits>
class SlotMap
{
    static_assert(SlotBits + kGenerationBits <= 64, "slot bits plus generation bits must fit in a 64-bit id");
private:
    static constexpr std::uint32_t kSlotCount   = (std::uint32_t{1} << SlotBits) - 1;
    std::unique_ptr<Order []> m_orders          = std::make_unique_for_overwrite<Order []>(kSlotCount + 1);
    std::unique_ptr<Slot []> m_stack            = std::make_unique_for_overwrite<Slot []>(kSlotCount);
    std::uint32_t m_counter {kSlotCount};

    [[noreturn]] void slotMapFailure(std::string_view msg) const
    {
        std::cerr << "Slot map: " << msg << '\n';
        std::abort();
    }

public:
    SlotMap()
    {
        for(std::uint32_t i {0}; i < kSlotCount; ++i)
        {
            m_stack[i] = kSlotCount - i;
        }
    }

    bool full() const { return m_counter == 0; }

    bool oneMoreLeft() const { return m_counter == 1; }

    Slot allocate()
    {
        if(full()) [[unlikely]]
        {
            slotMapFailure("Allocating on a full map");
        }
        --m_counter;
        Slot slot = m_stack[m_counter];
        m_orders[slot].m_in_use = 1;
        return slot;
    }

    void release(Slot slot)
    {
        if(slot == 0) [[unlikely]]
        {
            slotMapFailure("Invalid slot, zero is a reserved sentinel value for kNoSlot");
        }
        if(slot > kSlotCount) [[unlikely]]
        {
            slotMapFailure("Invalid slot, slot > max slot number");
        }
        if(m_orders[slot].m_in_use == 0) [[unlikely]]
        {
            slotMapFailure("This slot is vacant");
        }
        Order fresh {};
        fresh.m_generation = m_orders[slot].m_generation;
        m_orders[slot] = fresh;
        ++m_orders[slot].m_generation;
        m_stack[m_counter] = slot;
        ++m_counter;
    }

    Order& get(Slot slot)
    {
        if(slot == 0) [[unlikely]]
        {
            slotMapFailure("Invalid slot, zero is a reserved sentinel value for kNoSlot");
        }
        if(slot > kSlotCount) [[unlikely]]
        {
            slotMapFailure("Invalid slot, slot > max slot number");
        }
        return m_orders[slot];
    }
    const Order& get(Slot slot) const
    {
        if(slot == 0) [[unlikely]]
        {
            slotMapFailure("Invalid slot, zero is a reserved sentinel value for kNoSlot");
        }
        if(slot > kSlotCount) [[unlikely]]
        {
            slotMapFailure("Invalid slot, slot > max slot number");
        }
        return m_orders[slot];
    }

    std::uint64_t packId(Slot slot) const
    {
        const Order& order = get(slot);
        if(order.m_in_use == 0) [[unlikely]]
        {
            slotMapFailure("Packing an id for a slot that is not in use, slot = " + std::to_string(slot));
        }
        std::uint64_t generation = order.getGeneration();
        return (generation << SlotBits) + slot;
    }
    static constexpr std::uint64_t getGeneration(std::uint64_t id)
    {
        return id >> SlotBits;
    }
    static constexpr Slot getSlot(std::uint64_t id)
    {
        std::uint64_t mask = ~((~(0ULL)) << SlotBits);
        return static_cast<Slot>(id & mask);
    }
    LookupResult lookup(std::uint64_t id) const
    {   
        Slot slot = getSlot(id);
        if(slot == kNoSlot)
        {
            return {IdState::NeverIssued};
        }
        const Order& order = get(slot);
        std::uint64_t order_generation = order.getGeneration();
        std::uint64_t order_cmp = getGeneration(id);
        if(order_generation > order_cmp)
        {
            return {IdState::Gone};
        }
        else if(order_generation < order_cmp)
        {
            return {IdState::NeverIssued};
        }
        else {
            if(order.m_in_use == 0)
            {
                return {IdState::NeverIssued};
            }
            return {IdState::Live, slot};
        }
    }

    SlotMap(SlotMap&&) = delete;
    SlotMap& operator= (SlotMap&&) = delete;
};

#endif