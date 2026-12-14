#ifndef LINKED_QUEUE_H
#define LINKED_QUEUE_H

#include <iostream>
#include <cstdint>
#include <cstdlib>
#include "slot_map.h"

template <std::uint32_t slotmap_bits>
class LinkedQueue
{
private:
    SlotMap<slotmap_bits>& m_slotmap;

public:
    struct Level
    {
        std::uint32_t head {kNoSlot};
        std::uint32_t tail {kNoSlot};
    };

    explicit LinkedQueue(SlotMap<slotmap_bits>& slotmap): m_slotmap {slotmap}
    {
    }
    bool append(Level& level, std::uint32_t slot)
    {
        Order& order = m_slotmap.get(slot);
        if(!order.getInUse()) [[unlikely]]
        {
            std::cerr << "The order's in_use is somehow 0 instead of 1???\n";
            std::abort();
        }
        bool is_empty = false;
        if(level.head == kNoSlot)
        {
            is_empty = true;
            order.order_prev = kNoSlot;
            order.order_next = kNoSlot;
            level.head = slot;
            level.tail = slot;
        }
        else {
            m_slotmap.get(level.tail).order_next = slot;
            order.order_prev = level.tail;
            order.order_next = kNoSlot;
            level.tail = slot;
        }
        return is_empty;
    }
    std::uint32_t front(const Level& level) const
    {
        if(level.head == kNoSlot) [[unlikely]]
        {
            std::cerr << "The head is empty??? Something ain't right\n";
            std::abort();
        }
        return level.head;
    }
    bool remove(Level& level, std::uint32_t slot)
    {
        Order& order = m_slotmap.get(slot);
        if(!order.getInUse()) [[unlikely]]
        {
            std::cerr << "LinkedQueue::remove: slot " << slot << " is not in use???\n";
            std::abort();
        }

        bool last_one = false;
        if(order.order_prev == kNoSlot && order.order_next == kNoSlot)
        {
            if(level.head != slot) [[unlikely]]
            {
                std::cerr << "You picked the wrong level fool\n";
                std::abort();
            }
            last_one    = true;
            level.head  = kNoSlot;
            level.tail  = kNoSlot;
        }
        else if(order.order_prev == kNoSlot)
        {
            if(level.head != slot) [[unlikely]]
            {
                std::cerr << "You picked the wrong level fool\n";
                std::abort();
            }
            m_slotmap.get(order.order_next).order_prev = kNoSlot;
            level.head = order.order_next;
        }
        else if(order.order_next == kNoSlot)
        {
            if(level.tail != slot) [[unlikely]]
            {
                std::cerr << "You picked the wrong level fool\n";
                std::abort();
            }
            m_slotmap.get(order.order_prev).order_next = kNoSlot;
            level.tail = order.order_prev;
        }
        else
        {
            Order& prev_order = m_slotmap.get(order.order_prev);
            Order& next_order = m_slotmap.get(order.order_next);
            prev_order.order_next = order.order_next;
            next_order.order_prev = order.order_prev;
        }
        return last_one;
    }
    bool empty(const Level& level) const
    {
        return level.head == kNoSlot;
    }
};

#endif