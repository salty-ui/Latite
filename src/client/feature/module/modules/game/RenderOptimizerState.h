#pragma once
#include <atomic>
#include <cstdint>

// Shared, lock-free state between the Render Optimizer module (writes, from the client update event)
// and the ActorRenderDispatcher hook (reads, from the render path). Plain atomics so neither side ever blocks.
struct RenderOptimizerState {
    // --- written by the module ---
    std::atomic<bool> entityCulling { false };   // occlusion culling master switch (already includes "module enabled")
    std::atomic<bool> distanceCulling { false }; // distance culling master switch (already includes "module enabled")
    std::atomic<bool> debugStats { false };
    std::atomic<float> alwaysRenderRadius { 4.f };  // never cull anything closer than this
    std::atomic<float> keepPlayersRadius { 32.f };  // never occlusion-cull players closer than this
    std::atomic<float> maxCullDistance { 64.f };    // only run the (costly) occlusion test inside this range
    std::atomic<float> entityDistance { 64.f };     // distance culling limit for non-player, non-item entities
    std::atomic<float> itemDistance { 24.f };       // distance culling limit for dropped items
    std::atomic<int> recheckMs { 50 };              // how long a "hidden" verdict is reused

    // --- written by LevelRenderer_renderLevel hook ---
    // > 0 while the game is inside LevelRenderer::renderLevel. Culling only ever happens in that window,
    // so Latite's own HUD actor drawing and any vanilla UI previews are never touched.
    std::atomic<int> worldRenderDepth { 0 };

    // --- statistics (written by the hook, drained by the module when debugStats is on) ---
    std::atomic<uint32_t> statSeen { 0 };           // actor render calls seen inside renderLevel
    std::atomic<uint32_t> statOcclusionTests { 0 }; // verdicts computed (cache misses)
    std::atomic<uint32_t> statCulledOcclusion { 0 };
    std::atomic<uint32_t> statCulledDistance { 0 };

    static RenderOptimizerState& get() {
        static RenderOptimizerState instance;
        return instance;
    }
};
