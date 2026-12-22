#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"
#include <atomic>
#include <vector>

namespace SDK {
    class Level;
    class LocalPlayer;
}

// InteractionDelay (client-side Respawn Anchor optimizer)
//
// Same idea as the Java "anchor optimizer" mods: when you explode a charged Respawn Anchor, your client removes it
// straight away instead of waiting for the server's block update, so you can place a block (or another anchor) in
// that spot immediately. Nothing extra is sent to the server.
//
// Limits (read these): Latite can't read an anchor's charge, so the module counts the glowstone clicks YOU make on
// each anchor and only predicts an explosion for anchors it saw you charge. It can't read the dimension either,
// so turn Predict Explosion off in the Nether/End (anchors don't explode there).
// If a prediction was wrong the server corrects your client the next time you touch that block.
class InteractionDelay : public Module {
public:
    InteractionDelay();
    ~InteractionDelay() override = default;

    void onEnable() override;
    void onDisable() override;

private:
    struct Anchor {
        int x = 0, y = 0, z = 0;
        int charge = 0;    // glowstone clicks we made on it (max 4)
        int lastTick = 0;
    };

    struct Predict {
        int x = 0, y = 0, z = 0;
        int executeTick = 0;
    };

    void onClick(Event& ev); // input thread: flag only
    void onTick(Event& ev);  // game tick: all game access

    void handleClick(SDK::LocalPlayer* lp, SDK::Level* level, int tick);
    void runPredictions(int tick);
    Anchor* findAnchor(int x, int y, int z);
    void dropStaleAnchors(int tick);

    // --- settings ---
    ValueType predictExplosion = BoolValue(true);
    ValueType hideDelayTicks = IntValue(1);
    ValueType debugLog = BoolValue(false);

    // --- runtime state ---
    std::atomic<bool> rightPressed { false };
    std::atomic<int> tickCounter { 0 };
    std::vector<Anchor> anchors;   // tick thread only
    std::vector<Predict> pending;  // tick thread only
};
