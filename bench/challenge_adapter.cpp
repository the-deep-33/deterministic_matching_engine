// Connects the engine to github.com/flash1-dev/matching-engine-benchmark. The engine itself is unchanged.
// From inside the matching-engine-benchmark folder, with REPO as the path to this repo:
//   g++ -std=c++20 -O3 -march=native -DNDEBUG -fPIC -shared -I api -I $REPO/include $REPO/bench/challenge_adapter.cpp -o engine.so
#include <array>
#include <bit>
#include <compare>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <immintrin.h>
#define private public // only for the best-price and depth questions, which the engine has no public way to answer
#include "engine.h"
#include "linked_queue.h"
#undef private
#include "matching_engine_api.h"

namespace {
constexpr std::int32_t kMaxPrice = 100'000'000;

const me_transport_t* T; void* S;
void push(const me_report_t& r) { while(!T->push(S, &r)) _mm_pause(); }

struct Info { std::uint64_t engine_id; std::int64_t price; std::uint8_t side; };
std::vector<Info> info; // by client order id
// The engine ignores a sequence number it has already seen. A modify is two calls here (cancel and new order), and so is
// an IOC with a leftover, so the engine gets its own numbers and the reports carry the benchmark's (sink.seq).
std::int64_t calls {0};

// The client's order id doubles as the participant, so every order has a different owner:
// self-trade prevention and the 200 cap never trigger, and FILL hands the client id straight back.
struct Sink
{
    enum class Doing { New, Cancel, ModifyCancel, ModifyNew } doing {};
    std::uint64_t seq {}, client {}; std::int64_t left {}; bool refused {};
    void ack(std::int64_t, std::int64_t, std::int64_t p, std::uint64_t id, Side s, std::int64_t price, std::int64_t q)
    {
        info[(std::size_t)p] = {id, price, (std::uint8_t)s}; left = 0;
        if(doing == Doing::ModifyNew) return;
        me_report_t r {}; r.type = ME_ORDER_ACK; r.sequence_number = seq; r.order_id = client; r.side = (std::uint8_t)s; r.price_ticks = price; r.quantity = (std::uint32_t)q; push(r);
    }
    void fill(std::int64_t, std::int64_t, std::int64_t p, std::uint64_t, std::int64_t, char role, std::int64_t price, std::int64_t q, std::int64_t)
    {
        if(role != 'M') return;
        me_report_t r {}; r.type = ME_TRADE; r.sequence_number = seq; r.price_ticks = price; r.quantity = (std::uint32_t)q; r.maker_order_id = (std::uint64_t)p; r.taker_order_id = client; push(r);
    }
    void trade(std::int64_t, std::int64_t, std::int64_t, std::uint64_t, std::int64_t, std::int64_t, Side) {}
    void add(std::int64_t, std::int64_t, std::uint64_t, Side, std::int64_t, std::int64_t q) { left = q; }
    void cancelled(std::int64_t, std::int64_t, std::int64_t p, std::uint64_t, std::int64_t, CancelType)
    {
        refused = false; if(doing == Doing::ModifyCancel) return;
        me_report_t r {}; r.type = ME_CANCEL_ACK; r.sequence_number = seq; r.order_id = (std::uint64_t)p; r.side = info[(std::size_t)p].side; r.price_ticks = info[(std::size_t)p].price; push(r);
    }
    void remove(std::int64_t, std::int64_t, std::uint64_t, std::int64_t) {}
    void reject(std::int64_t, std::int64_t, std::int64_t, BadRequest why)
    {
        if(why != BadRequest::TOO_LATE && why != BadRequest::NOT_YOURS) { std::fprintf(stderr, "engine refused an order, reason %d\n", (int)why); std::abort(); }
        refused = true; me_report_t r {}; r.type = doing == Doing::ModifyCancel ? ME_MODIFY_REJECT : ME_CANCEL_REJECT; r.sequence_number = seq; r.order_id = client; push(r);
    }
};
using E = Engine<kSlotBits, Sink, LinkedQueue<kSlotBits>>;
Sink sink; std::unique_ptr<SlotMap<kSlotBits>> slots; std::unique_ptr<E> engine;
}
extern "C" {
void engine_init(uint64_t, const me_transport_t* t, void* s)
{
    T = t; S = s; calls = 0; info.assign(kMaxParticipants, {}); slots = std::make_unique<SlotMap<kSlotBits>>();
    engine = std::make_unique<E>(*slots, sink, Price {1}, Price {kMaxPrice});
}
void engine_shutdown(void) { engine.reset(); slots.reset(); }
void engine_on_new_order(const new_order_t* o)
{
    sink.doing = Sink::Doing::New; sink.seq = o->sequence_number; sink.client = o->order_id;
    const auto who = (std::int64_t)o->order_id;
    engine->acceptOrder({++calls, 0, who, o->price_ticks, o->quantity, o->side ? Side::Sell : Side::Buy});
    if(o->ioc && sink.left > 0) { sink.doing = Sink::Doing::Cancel; engine->cancelOrder({++calls, 0, who, info[o->order_id].engine_id}); }
}
void engine_on_cancel(const cancel_t* c)
{
    sink.doing = Sink::Doing::Cancel; sink.seq = c->sequence_number; sink.client = c->order_id;
    if(c->order_id >= info.size()) { sink.reject(0, 0, 0, BadRequest::NOT_YOURS); return; } // no such order was ever sent
    engine->cancelOrder({++calls, 0, (std::int64_t)c->order_id, info[c->order_id].engine_id});
}
void engine_on_modify(const modify_t* m)
{
    sink.seq = m->sequence_number; sink.client = m->order_id; const auto who = (std::int64_t)m->order_id;
    sink.doing = Sink::Doing::ModifyCancel;
    if(m->order_id >= info.size()) { sink.reject(0, 0, 0, BadRequest::NOT_YOURS); return; }
    engine->cancelOrder({++calls, 0, who, info[m->order_id].engine_id});
    if(sink.refused) return;
    sink.doing = Sink::Doing::ModifyNew; engine->acceptOrder({++calls, 0, who, m->new_price_ticks, m->new_quantity, m->side ? Side::Sell : Side::Buy});
    me_report_t r {}; r.type = ME_MODIFY_ACK; r.sequence_number = m->sequence_number; r.order_id = m->order_id; r.side = m->side; r.price_ticks = m->new_price_ticks; r.quantity = m->new_quantity; push(r);
}
void engine_flush(void) {}
int64_t engine_query_best_bid(void) { const int p = engine->m_price_levels.best<BuyTraits>().getPrice(); return p == 0 ? INT64_MIN : p; }
int64_t engine_query_best_ask(void) { const int p = engine->m_price_levels.best<SellTraits>().getPrice(); return p == INT32_MAX ? INT64_MAX : p; }
uint64_t engine_query_depth_at(int64_t price, uint8_t side)
{
    if(price < 1 || price > kMaxPrice) return 0;
    std::uint64_t sum = 0;
    for(Slot s = engine->m_price_levels.m_levels[(std::size_t)(price - 1)].head; s; s = slots->get(s).order_next) if((slots->get(s).getSide() == Side::Sell) == (side == 1)) sum += (std::uint64_t)slots->get(s).remaining_qty.getQuantity();
    return sum;
}
}
