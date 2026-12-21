#ifndef ADAPTER_TABLE_H
#define ADAPTER_TABLE_H

#include <iostream>
#include <cstdlib>
#include <cstdint>
#include <unordered_map>
#include "types.h"

class AdapterTable
{
private:
    std::unordered_map<std::int64_t, std::uint64_t> m_seq_to_order;
    std::unordered_map<std::uint64_t, std::int64_t> m_order_to_seq;
public:
    std::uint64_t seqToOrder(std::int64_t seq) const
    {
        auto it = m_seq_to_order.find(seq);
        if(it != m_seq_to_order.end())
        {
            return it->second;
        }
        return kNoSlot; // Basically telling the caller that there is no order tied to this seq number
    }
    std::int64_t orderToSeq(std::uint64_t order_id) const
    {
        auto it = m_order_to_seq.find(order_id);
        if(it != m_order_to_seq.end())
        {
            return it->second;
        }
        std::cerr << "Invalid order lookup request for order_id = " << order_id << "\n";
        std::abort();
    }
    void record(std::int64_t seq, std::uint64_t order_id)
    {
        m_order_to_seq[order_id]    = seq;
        m_seq_to_order[seq]         = order_id;
    }
};

#endif