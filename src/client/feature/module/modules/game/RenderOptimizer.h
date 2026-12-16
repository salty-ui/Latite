#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"
#include <chrono>

// Render Optimizer
//
// Implemented (backed by verified hooks/APIs in this Latite tree):
//   - Entity culling: skips ActorRenderDispatcher::render for entities with no line of sight to the camera.
//   - Distance culling: skips rendering of far entities / dropped items (players are never distance culled).
//
// NOT implemented (no verified hook or SDK access in this tree, see README): block entity culling, chunk
// rendering optimizer, particle optimizer, animation optimizer.
class RenderOptimizer : public Module {
public:
    RenderOptimizer();
    ~RenderOptimizer() override = default;

    void onEnable() override;
    void onDisable() override;

private:
    void onUpdate(Event& ev);
    void syncState();

    // --- entity culling (occlusion) ---
    ValueType entityCulling = BoolValue(true);
    ValueType alwaysRenderRadius = FloatValue(4.f);
    ValueType keepPlayersRadius = FloatValue(32.f);
    ValueType maxCullDistance = FloatValue(64.f);
    ValueType recheckMs = IntValue(50);

    // --- distance culling ---
    ValueType distanceCulling = BoolValue(false);
    ValueType entityDistance = FloatValue(64.f);
    ValueType itemDistance = FloatValue(24.f);

    // --- diagnostics ---
    ValueType debugStats = BoolValue(false);

    std::chrono::steady_clock::time_point lastLog {};
};
