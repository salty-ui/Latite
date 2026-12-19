#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"
#include <atomic>
#include <vector>

namespace SDK {
    class Actor;
    class Level;
    class LocalPlayer;
}

// CrystalRemover
//
// Client-side "remove the crystal as soon as I hit it" (what Marlow's crystal optimizer does on Java).
// Latite's SDK has no function that removes an entity, so instead the crystal you just hit is moved far below the
// world on YOUR client only (position + hitbox), which hides it and stops it blocking your crosshair immediately,
// without waiting for the server's remove packet. The server is not told anything. When the server really removes
// the crystal, the entity disappears normally. If it is still alive after "Restore After", it is put back, so a
// hit the server rejected never leaves a permanently invisible crystal.
class CrystalRemover : public Module {
public:
    CrystalRemover();
    ~CrystalRemover() override = default;

    void onEnable() override;
    void onDisable() override;

private:
    struct Hidden {
        uint64_t runtimeId = 0;
        Vec3 pos {};
        Vec3 posOld {};
        Vec3 boxLower {};
        Vec3 boxHigher {};
        int hiddenTick = 0;
    };

    struct Pending {
        uint64_t runtimeId = 0;
        int hideAtTick = 0;
    };

    void onClick(Event& ev); // input thread: sets a flag only
    void onTick(Event& ev);  // game tick: all game access

    void findTarget(SDK::Level* level);
    void hide(SDK::Actor* actor, int tick);
    void updateHidden(SDK::Level* level, int tick);
    void restoreAll(SDK::Level* level);
    bool isHidden(uint64_t runtimeId) const;

    // --- settings ---
    ValueType hideOnHit = BoolValue(true);
    ValueType reach = FloatValue(6.0f);          // only crystals this close along your crosshair count as "hit"
    ValueType hideDelayTicks = IntValue(1);      // wait this many ticks after your click before hiding
    ValueType restoreMs = IntValue(1000);        // put it back if the server hasn't removed it by then
    ValueType crystalTypeId = IntValue(71);      // entity type id to treat as a crystal (name match always works too)
    ValueType debugLog = BoolValue(false);

    // --- runtime state ---
    std::atomic<bool> leftPressed { false };
    std::atomic<int> tickCounter { 0 };
    std::vector<Pending> pending; // tick thread only
    std::vector<Hidden> hidden;   // tick thread only
};
