#include "pch.h"
#include "RenderOptimizer.h"
#include "RenderOptimizerState.h"

#include "client/event/events/UpdateEvent.h"
#include "util/Logger.h"

RenderOptimizer::RenderOptimizer()
    : Module("RenderOptimizer", L"Render Optimizer",
             L"Skips rendering work for entities you cannot see. Reduces FPS drops in crowded areas.", GAME) {
    // Entity culling
    addSetting("entityCulling", L"Entity Culling",
               L"Skip rendering entities that are completely hidden behind solid blocks.", entityCulling);
    addSliderSetting("alwaysRenderRadius", L"Always Render Radius",
                     L"Entities closer than this (in blocks) are never culled.", alwaysRenderRadius, FloatValue(0.f),
                     FloatValue(16.f), FloatValue(0.5f), "entityCulling"_istrue);
    addSliderSetting("keepPlayersRadius", L"Always Render Players Radius",
                     L"Players closer than this (in blocks) are never culled, so nearby PvP targets stay visible.",
                     keepPlayersRadius, FloatValue(0.f), FloatValue(128.f), FloatValue(1.f), "entityCulling"_istrue);
    addSliderSetting("maxCullDistance", L"Max Culling Distance",
                     L"Only check visibility for entities closer than this. Farther entities render normally.",
                     maxCullDistance, FloatValue(8.f), FloatValue(128.f), FloatValue(1.f), "entityCulling"_istrue);
    addSliderSetting("recheckMs", L"Hidden Recheck Interval",
                     L"How long (ms) a 'hidden' result is reused while you and the entity stand still. Lower = "
                     L"more accurate, higher = less CPU.",
                     recheckMs, IntValue(0), IntValue(500), IntValue(10), "entityCulling"_istrue);

    // Distance culling
    addSetting("distanceCulling", L"Distance Culling", L"Skip rendering entities beyond a set distance.",
               distanceCulling);
    addSliderSetting("entityDistance", L"Entity Distance", L"Mobs and other entities farther than this are not drawn.",
                     entityDistance, FloatValue(8.f), FloatValue(256.f), FloatValue(1.f), "distanceCulling"_istrue);
    addSliderSetting("itemDistance", L"Item Distance", L"Dropped items farther than this are not drawn.", itemDistance,
                     FloatValue(4.f), FloatValue(128.f), FloatValue(1.f), "distanceCulling"_istrue);

    // Diagnostics
    addSetting("debugStats", L"Debug Stats",
               L"Write culling statistics to the Latite log every 5 seconds, to measure the effect.", debugStats);

    listen<UpdateEvent>(static_cast<EventListenerFunc>(&RenderOptimizer::onUpdate));
}

void RenderOptimizer::syncState() {
    auto& st = RenderOptimizerState::get();
    st.entityCulling.store(std::get<BoolValue>(entityCulling).value, std::memory_order_relaxed);
    st.distanceCulling.store(std::get<BoolValue>(distanceCulling).value, std::memory_order_relaxed);
    st.debugStats.store(std::get<BoolValue>(debugStats).value, std::memory_order_relaxed);
    st.alwaysRenderRadius.store(std::get<FloatValue>(alwaysRenderRadius).value, std::memory_order_relaxed);
    st.keepPlayersRadius.store(std::get<FloatValue>(keepPlayersRadius).value, std::memory_order_relaxed);
    st.maxCullDistance.store(std::get<FloatValue>(maxCullDistance).value, std::memory_order_relaxed);
    st.entityDistance.store(std::get<FloatValue>(entityDistance).value, std::memory_order_relaxed);
    st.itemDistance.store(std::get<FloatValue>(itemDistance).value, std::memory_order_relaxed);
    st.recheckMs.store(std::get<IntValue>(recheckMs).value, std::memory_order_relaxed);
}

void RenderOptimizer::onEnable() {
    syncState();
    lastLog = std::chrono::steady_clock::now();
}

void RenderOptimizer::onDisable() {
    // Switch both features off so the hook falls straight through to vanilla behaviour.
    auto& st = RenderOptimizerState::get();
    st.entityCulling.store(false, std::memory_order_relaxed);
    st.distanceCulling.store(false, std::memory_order_relaxed);
    st.debugStats.store(false, std::memory_order_relaxed);
}

void RenderOptimizer::onUpdate(Event&) {
    syncState();

    if (!std::get<BoolValue>(debugStats).value) return;

    auto now = std::chrono::steady_clock::now();
    if (now - lastLog < std::chrono::seconds(5)) return;
    lastLog = now;

    auto& st = RenderOptimizerState::get();
    uint32_t seen = st.statSeen.exchange(0, std::memory_order_relaxed);
    uint32_t tests = st.statOcclusionTests.exchange(0, std::memory_order_relaxed);
    uint32_t occ = st.statCulledOcclusion.exchange(0, std::memory_order_relaxed);
    uint32_t dist = st.statCulledDistance.exchange(0, std::memory_order_relaxed);

    Logger::Info("[RenderOptimizer] last 5s: actor render calls seen in world pass = {}, occlusion tests run = {}, "
                 "skipped (occluded) = {}, skipped (distance) = {}",
                 seen, tests, occ, dist);
}
