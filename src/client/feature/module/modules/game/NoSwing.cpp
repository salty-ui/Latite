#include "pch.h"
#include "NoSwing.h"

#include <atomic>

#include "client/event/events/TickEvent.h"
#include "mc/common/world/actor/Actor.h"
#include "vhook/vtable_hook.h"

namespace {
    constexpr size_t swingVtableSlot = 0x6E; // same slot SDK::Actor::swing() uses

    using SwingFn = void(__fastcall*)(SDK::Actor*);

    SwingFn g_origSwing = nullptr;               // must outlive the hook: vh::unhook reads it back
    void** g_hookedSlot = nullptr;               // the vtable slot we patched, null when not hooked
    std::atomic<SDK::Actor*> g_localPlayer { nullptr };
    std::atomic<bool> g_blockSwing { false };

    void __fastcall SwingDetour(SDK::Actor* self) {
        // Only ever skip the local player's swing.
        if (g_blockSwing.load(std::memory_order_relaxed) && self == g_localPlayer.load(std::memory_order_relaxed)) {
            return;
        }
        if (g_origSwing) g_origSwing(self);
    }

    void hookSwing(SDK::Actor* localPlayer) {
        if (g_hookedSlot || !localPlayer) return; // never hook twice: the "original" would become our own detour

        void** vtable = *reinterpret_cast<void***>(localPlayer);
        if (!vtable) return;

        void** slot = vtable + swingVtableSlot;
        if (!*slot) return;

        vh::hook(reinterpret_cast<LPVOID*>(slot), reinterpret_cast<LPVOID>(&SwingDetour),
                 reinterpret_cast<LPVOID*>(&g_origSwing));
        g_hookedSlot = slot;
    }

    void unhookSwing() {
        g_blockSwing = false;
        g_localPlayer = nullptr;
        if (!g_hookedSlot) return;

        vh::unhook(reinterpret_cast<LPVOID*>(g_hookedSlot));
        g_hookedSlot = nullptr;
    }
}

NoSwing::NoSwing()
    : Module("NoSwing", L"NoSwing", L"Stops your arm swinging when you attack, place blocks or use items.", GAME) {
    addSetting("blockSwing", L"Block Swing Animation", L"Don't play your swing animation.", blockSwing);

    listen<TickEvent>(static_cast<EventListenerFunc>(&NoSwing::onTick));
}

NoSwing::~NoSwing() {
    // Always put the game's own function back before this DLL can be unloaded.
    unhookSwing();
}

void NoSwing::onDisable() {
    unhookSwing();
}

void NoSwing::onTick(Event&) {
    auto* ci = SDK::ClientInstance::get();
    auto* lp = ci ? ci->getLocalPlayer() : nullptr;
    if (!lp) {
        g_localPlayer = nullptr; // not in a world: nothing to compare against
        return;
    }

    auto* actor = reinterpret_cast<SDK::Actor*>(lp);
    g_localPlayer = actor;
    g_blockSwing = std::get<BoolValue>(blockSwing).value;
    hookSwing(actor); // patched lazily, the first tick we are in a world
}
