#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"
#include <atomic>
#include <array>
#include <chrono>

namespace SDK {
    class Actor;
    class HitResult;
    class Level;
    class LocalPlayer;
}

// COPT (tick-based)
//
// Everything that touches the game runs from TickEvent (the level tick). Input events only set flags, they
// never call into the game. Timings are counted in game ticks (50 ms) instead of wall-clock milliseconds, so
// there is no tick/timer quantization jitter and the module can never act more than once per tick.
class COPT : public Module {
public:
    COPT();
    ~COPT() override = default;

    void onEnable() override;
    void onDisable() override;

private:
    using Clock = std::chrono::steady_clock;

    enum class BreakMode { Crosshair = 0, Nearest = 1 };
    enum class PlaceMethod { BuildBlock = 0, UseItemOn = 1 };

    // events
    void onClick(Event& ev);     // input thread: flags only
    void onKeyUpdate(Event& ev); // input thread: tracks the crystal bind / other hotbar keys, flags only
    void onTick(Event& ev);      // game tick: all game access

    // state
    void resetState();
    void restoreHotbar(SDK::LocalPlayer* lp);

    // features
    void tickPlacement(SDK::LocalPlayer* lp, SDK::Level* level);
    void tickBreaking(SDK::LocalPlayer* lp, SDK::Level* level);
    bool canPlaceAt(SDK::LocalPlayer* lp, SDK::HitResult* hit) const;
    bool crystalOccupies(SDK::Level* level, SDK::HitResult* hit) const;
    SDK::Actor* findCrystalTarget(SDK::Level* level, SDK::HitResult* hit) const;
    bool prepareHotbar(SDK::LocalPlayer* lp);

    // --- settings ---
    static constexpr int otherSlotCount = 8; // enough for every hotbar slot not used for crystals

    ValueType crystalBindKey1 = KeyValue('1'); // either of these arms COPT when pressed
    ValueType crystalBindKey2 = KeyValue(0);   // KeyValue(0) = unbound/disabled, same convention Module.h uses
    std::array<ValueType, otherSlotCount> otherSlotKeys = {
        KeyValue(0), KeyValue(0), KeyValue(0), KeyValue(0), KeyValue(0), KeyValue(0), KeyValue(0), KeyValue(0)
    }; // pressing any bound one of these disarms COPT
    ValueType holdToPlace = BoolValue(true);
    ValueType clickDelayMs = IntValue(100);          // ms between placement attempts while holding, 1-300
    ValueType instantFirstPlace = BoolValue(true);   // first attempt right after the press (after the short delay)
    ValueType firstPlaceDelayMs = IntValue(30);      // small delay before the very first attempt
    EnumData placeMethod;
    ValueType skipOccupied = BoolValue(true);        // don't place where a crystal already is
    ValueType placeRange = FloatValue(4.0f);
    ValueType requireValidBase = BoolValue(true);
    ValueType topFaceOnly = BoolValue(true);
    ValueType requireFreeSpace = BoolValue(true);
    ValueType autoBreak = BoolValue(false);
    EnumData breakMode;
    ValueType breakInterval = IntValue(100);
    ValueType breakRange = FloatValue(4.0f);
    ValueType autoSelect = BoolValue(false);
    ValueType restoreSlot = BoolValue(true);

    // --- runtime state (input flags are atomic: they are written by the input thread, read on the tick) ---
    std::atomic<bool> rightHeld { false };
    std::atomic<bool> armed { false }; // true only while the crystal bind is the last hotbar key pressed
    std::atomic<bool> firstAttempt { true };
    std::atomic<bool> restorePending { false };
    std::atomic<int> pressTick { 0 };
    std::atomic<int> tickCounter { 0 };
    Clock::time_point pressTime {};
    int previousSlot = -1; // tick thread only
    int lastPlaceTick = -1000;
    int lastBreakTick = -1000;
    uint64_t lastBreakTarget = 0;
    int lastBreakTargetTick = -1000;
};
