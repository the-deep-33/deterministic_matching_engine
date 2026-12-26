#ifndef TEXT_SINK_H
#define TEXT_SINK_H

#include <iostream>
#include <cstdint>
#include <string_view>
#include "messages.h"
#include "types.h"
#include "adapter_table.h"

class TextSink
{
private:
    AdapterTable& m_adapter_table;
    template<typename First, typename... Rest>
    void println(const First& first, const Rest&... rest)
    {
        std::cout << first;
        ((std::cout << ' ' << rest), ...);
        std::cout << '\n';
    }

    constexpr char printSide(Side side)
    {
        switch(side)
        {
            case Side::Buy:
                return 'B';
            case Side::Sell:
                return 'S';
        }
        return '?';
    }

    std::string_view BadReqToText(BadRequest req)
    {
        switch(req)
        {
            case BadRequest::BAD_QTY:
                return "BAD_QUANTITY";
            case BadRequest::BAD_PRICE:
                return "BAD_PRICE";
            case BadRequest::BAD_PARTICIPANT:
                return "BAD_PARTICIPANT";
            case BadRequest::NOT_YOURS:
                return "NOT_YOURS";
            case BadRequest::TOO_LATE:
                return "TOO_LATE";
            case BadRequest::TOO_MANY_ORDERS:
                return "TOO_MANY_ORDERS";
            case BadRequest::FULL_BOOK:
                return "FULL_BOOK";
        }
        return "?";
    }

    std::string_view CancelTypeToText(CancelType cancel)
    {
        switch(cancel)
        {
            case CancelType::User:
                return "USER";
            case CancelType::STP:
                return "STP";
        }
        return "?";
    }

public:
    explicit TextSink(AdapterTable& adapter_table) : m_adapter_table {adapter_table}
    {

    }
    void fill(std::int64_t seq, std::int64_t time, std::int64_t participant, std::uint64_t order,
                    std::int64_t trade, char role, std::int64_t price, std::int64_t quantity, std::int64_t remaining)
    {
        println(seq, time, "FILL", participant, m_adapter_table.orderToSeq(order), trade, role, price, quantity, remaining);
    }
    void ack(std::int64_t seq, std::int64_t time, std::int64_t participant, std::uint64_t order,
                Side side, std::int64_t price, std::int64_t quantity)
    {
        m_adapter_table.record(seq, order);
        println(seq, time, "ACK", participant, m_adapter_table.orderToSeq(order), printSide(side), price, quantity);
    }

    void reject(std::int64_t seq, std::int64_t time, std::int64_t participant, BadRequest req)
    {
        println(seq, time, "REJECT", participant, BadReqToText(req));
    }

    void trade(std::int64_t seq, std::int64_t time, std::int64_t trade, std::uint64_t order,
                    std::int64_t price, std::int64_t quantity, Side incoming_side)
    {
        println(seq, time, "TRADE", trade, m_adapter_table.orderToSeq(order), price, quantity, printSide(incoming_side));
    }

    void add(std::int64_t seq, std::int64_t time, std::uint64_t order, Side side,
                std::int64_t price, std::int64_t quantity)
    {
        println(seq, time, "ADD", m_adapter_table.orderToSeq(order), printSide(side), price, quantity);
    }

    void cancelled(std::int64_t seq, std::int64_t time, std::int64_t participant, std::uint64_t order,
                        std::int64_t quantity, CancelType cancel)
    {
        println(seq, time, "CANCELLED", participant, m_adapter_table.orderToSeq(order), quantity, CancelTypeToText(cancel));
    }

    void remove(std::int64_t seq, std::int64_t time, std::uint64_t order, std::int64_t quantity)
    {
        println(seq, time, "REMOVE", m_adapter_table.orderToSeq(order), quantity);
    }
};

#endif