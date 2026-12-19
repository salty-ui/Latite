#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"

// NoSwing
//
// Stops your arm swinging when you attack, place blocks or use items.
//
// How: the game starts every swing animation by calling the virtual function Actor::swing (vtable slot 0x6E, the same
// slot SDK::Actor::swing() calls). This module swaps that slot in the LOCAL player's vtable (same technique Latite's
// PacketHooks already use, via vh::hook) with a function that does nothing when the caller is you, and restores the
// original slot when the module is turned off or unloaded. Other players' swings are untouched.
class NoSwing : public Module {
public:
    NoSwing();
    ~NoSwing() override;

    void onDisable() override;

private:
    void onTick(Event& ev);

    ValueType blockSwing = BoolValue(true);
};
