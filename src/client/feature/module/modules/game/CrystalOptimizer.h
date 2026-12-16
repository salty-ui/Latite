#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"
#include <chrono>

namespace SDK {
    class Actor;
    class HitResult;
    class Level;
    class LocalPlayer;
}

// Crystal Optimizer
//
// Hold-to-place End Crystals, optional crystal breaking, hotbar helper and per-feature GUI settings.
// All game access goes through the existing Latite SDK (GameMode, HitResult, Level, PlayerInventory).
// Every call that touches game internals lives in the "SDK adapter" section of CrystalOptimizer.cpp so
// a version bump only needs that section re-verified.
class CrystalOptimizer : public Module {
public:
    CrystalOptimizer();
    ~CrystalOptimizer() override = default;

    void onEnable() override;
    void onDisable() override;

private:
    using Clock = std::chrono::steady_clock;

    enum class BreakMode {
        Crosshair = 0, // only the crystal under the crosshair ray
        Nearest = 1    // closest crystal inside the break range
    };

    enum class PlaceMethod {
        BuildBlock = 0, // GameMode::buildBlock
        UseItemOn = 1   // GameMode::useItemOn with the held item
    };

    // events
    void onClick(Event& ev);
    void onUpdate(Event& ev);
    void onTick(Event& ev);
    void run(); // shared body for onUpdate / onTick

    // state
    void resetState();
    void releaseRightHold(SDK::LocalPlayer* lp);

    // features
    void tickPlacement(SDK::LocalPlayer* lp, SDK::Level* level);
    void tickBreaking(SDK::LocalPlayer* lp, SDK::Level* level);
    bool canPlaceAt(SDK::LocalPlayer* lp, SDK::HitResult* hit) const;
    SDK::Actor* findCrystalTarget(SDK::Level* level, SDK::HitResult* hit) const;
    bool prepareHotbar(SDK::LocalPlayer* lp);
    void restoreHotbar(SDK::LocalPlayer* lp);

    [[nodiscard]] bool elapsed(Clock::time_point since, int ms) const;

    // --- settings (each one is its own GUI entry) ---
    // continuous placement
    ValueType holdToPlace = BoolValue(true);
    ValueType holdPlaceSpeed = IntValue(10);     // attempts per second while right-click is held
    ValueType placeInterval = IntValue(50);      // minimum ms between any two placement attempts
    EnumData placeMethod;                         // which GameMode call performs the placement
    ValueType runOnTick = BoolValue(true);        // run on the level tick instead of the frame update
    ValueType instantFirstPlace = BoolValue(true); // first attempt right after the press, no hold-speed wait
    // placement configuration
    ValueType placeRange = FloatValue(4.0f);
    ValueType requireValidBase = BoolValue(true); // obsidian / bedrock only
    ValueType topFaceOnly = BoolValue(true);
    ValueType requireFreeSpace = BoolValue(true); // two air blocks above the base
    // crystal interaction
    ValueType autoBreak = BoolValue(false);
    EnumData breakMode;
    ValueType breakInterval = IntValue(100);
    ValueType breakRange = FloatValue(4.0f);
    // hotbar helper
    ValueType autoSelect = BoolValue(false);
    ValueType restoreSlot = BoolValue(true);

    // --- runtime state ---
    bool rightHeld = false;
    bool firstAttempt = true;
    int previousSlot = -1; // slot to restore, -1 when nothing to restore
    Clock::time_point lastPlace {};
    Clock::time_point lastBreak {};
};
