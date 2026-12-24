#include <cstdint>
#include <iostream>
#include "adapter_table.h"
#include "engine.h"
#include "linked_queue.h"
#include "messages.h"
#include "price.h"
#include "slot_map.h"
#include "text_sink.h"
#include "types.h"

int main()
{
    std::ios::sync_with_stdio(false);

    AdapterTable table;
    TextSink sink {table};
    SlotMap<kSlotBits> slot_map;
    Engine<kSlotBits, TextSink, LinkedQueue<kSlotBits>> engine {
        slot_map,
        sink,
        Price {static_cast<Price::Rep>(kMinPriceTicks)},
        Price {static_cast<Price::Rep>(kMaxPriceTicks)}
    };

    std::int64_t seq;
    std::int64_t timestamp;
    char type;

    while(std::cin >> seq >> timestamp >> type)
    {
        if(type == 'N')
        {
            NewOrder new_order {};
            char side;
            new_order.seq       = seq;
            new_order.timestamp = timestamp;
            std::cin >> new_order.participant >> side >> new_order.price >> new_order.quantity;
            new_order.side      = (side == 'B') ? Side::Buy : Side::Sell;
            engine.acceptOrder(new_order);
        }
        else if(type == 'C')
        {
            CancelOrder cancel {};
            std::int64_t order_seq;
            cancel.seq          = seq;
            cancel.timestamp    = timestamp;
            std::cin >> cancel.participant >> order_seq;
            // The input names an order by its line, the engine knows it by its id
            cancel.order_id     = table.seqToOrder(order_seq);
            engine.cancelOrder(cancel);
        }
        else
        {
            std::cerr << "Unknown message type '" << type << "' at seq " << seq << '\n';
            return 1;
        }
    }
}
