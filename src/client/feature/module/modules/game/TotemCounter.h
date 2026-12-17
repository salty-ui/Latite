
#pragma once

#include "client/feature/module/Module.h"
#include <unordered_map>
#include <cstdint>

class Event;

class TotemCounter : public Module {
public:
    TotemCounter();

    void onPacketReceive(Event& ev);
    void onRenderNameTag(Event& ev);
    void onKeyUpdate(Event& ev);

private:
    // Each player's runtime ID gets its own counter.
    std::unordered_map<uint64_t, int> popCounts;

    // Independent keybind for clearing all counters.
    ValueType clearKey = KeyValue(0);

    void clearAll();
};
