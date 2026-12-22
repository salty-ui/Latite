#include "pch.h"
#include "NoSwing.h"

#include "client/event/events/TickEvent.h"
#include "mc/common/world/actor/Actor.h"
#include "vhook/vtable_hook.h"

namespace {
    void (__fastcall* origSwing)(SDK::Actor*) = nullptr; // the game's own swing function
    void** hookedSlot = nullptr;                          // the vtable slot we swapped (null = not hooked)
    SDK::Actor* localPlayer = nullptr;

    // Slot 0x6E is the same one SDK::Actor::swing() calls. Skip it for you only; everyone else swings as normal.
    void __fastcall swingDetour(SDK::Actor* self) {
        if (self != localPlayer && origSwing) origSwing(self);
    }

    void unhook() {
        localPlayer = nullptr;
        if (!hookedSlot) return;
        vh::unhook(reinterpret_cast<LPVOID*>(hookedSlot));
        hookedSlot = nullptr;
    }
}

NoSwing::NoSwing() : Module("NoSwing", L"NoSwing", L"Your hand stays still instead of swinging.", GAME) {
    listen<TickEvent>(static_cast<EventListenerFunc>(&NoSwing::onTick));
}

NoSwing::~NoSwing() { unhook(); } // always put the game's function back before the DLL can unload
void NoSwing::onDisable() { unhook(); }

void NoSwing::onTick(Event&) {
    auto* ci = SDK::ClientInstance::get();
    auto* lp = ci ? reinterpret_cast<SDK::Actor*>(ci->getLocalPlayer()) : nullptr;
    localPlayer = lp;
    if (!lp || hookedSlot) return;

    void** slot = *reinterpret_cast<void***>(lp) + 0x6E;
    if (!*slot) return;
    vh::hook(reinterpret_cast<LPVOID*>(slot), reinterpret_cast<LPVOID>(&swingDetour),
             reinterpret_cast<LPVOID*>(&origSwing));
    hookedSlot = slot;
}
