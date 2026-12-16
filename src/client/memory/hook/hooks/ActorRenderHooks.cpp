#include "pch.h"
#include "ActorRenderHooks.h"

#include <atomic>
#include <array>
#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>

#include "client/feature/module/modules/game/RenderOptimizerState.h"
#include "mc/Addresses.h"
#include "mc/common/client/game/ClientInstance.h"
#include "mc/common/client/renderer/ActorRenderDispatcher.h"
#include "mc/common/client/renderer/game/BaseActorRenderContext.h"
#include "mc/common/client/renderer/game/LevelRenderer.h"
#include "mc/common/world/actor/Actor.h"
#include "mc/common/world/level/block/Block.h"
#include "mc/common/world/level/BlockSource.h"
#include "util/VoxelRay.h"

namespace {
    std::shared_ptr<Hook> renderHook;

    // ---------------------------------------------------------------------------------------------
    // Block classification
    // ---------------------------------------------------------------------------------------------
    // The SDK exposes no "is this block opaque" query that is verified by existing Latite code, only
    // BlockSource::getBlock (used by WAILA) and the block's name. So occluders are recognised by name,
    // using a deliberately conservative allow-list of full, opaque cubes. Anything not on the list
    // (glass, leaves, slabs, stairs, fences, water, unknown/modded blocks ...) is treated as see-through,
    // which can only ever cause an entity to be rendered when it could have been culled, never the reverse.
    bool endsWith(std::string_view s, std::string_view suffix) {
        return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    bool isOpaqueBlockName(std::string_view n) {
        static constexpr std::string_view exact[] = {
            "stone", "cobblestone", "dirt", "coarse_dirt", "grass_block", "podzol", "mycelium", "sand", "red_sand",
            "gravel", "bedrock", "obsidian", "crying_obsidian", "netherrack", "end_stone", "deepslate",
            "cobbled_deepslate", "basalt", "smooth_basalt", "blackstone", "bricks", "sandstone", "red_sandstone",
            "clay", "hardened_clay", "andesite", "diorite", "granite", "tuff", "calcite", "glowstone", "tnt",
            "bookshelf", "snow", "polished_andesite", "polished_diorite", "polished_granite", "polished_deepslate",
            "polished_blackstone", "polished_basalt", "polished_tuff", "magma",
        };
        for (auto e : exact) {
            if (n == e) return true;
        }
        if (n == "slime_block" || n == "honey_block") return false;
        static constexpr std::string_view suffixes[] = {
            "_planks", "_log", "_wood", "_ore", "_bricks", "_concrete", "_terracotta", "_wool", "_block",
        };
        for (auto s : suffixes) {
            if (endsWith(n, s)) return true;
        }
        return false;
    }

    // Per-thread cache Block* -> opaque. Block pointers are stable palette entries, so the name is only
    // ever resolved once per distinct block state. thread_local => no locking, safe from any render thread.
    bool isOpaque(SDK::Block const* block) {
        if (!block) return false;
        thread_local std::unordered_map<SDK::Block const*, bool> cache = [] {
            std::unordered_map<SDK::Block const*, bool> m;
            m.reserve(4096);
            return m;
        }();

        auto it = cache.find(block);
        if (it != cache.end()) return it->second;

        bool opaque = false;
        if (auto* legacy = block->getBlockType()) {
            opaque = isOpaqueBlockName(legacy->name.getString());
        }
        cache.emplace(block, opaque);
        return opaque;
    }

    // ---------------------------------------------------------------------------------------------
    // Verdict cache
    // ---------------------------------------------------------------------------------------------
    struct CacheEntry {
        SDK::Actor const* actor = nullptr;
        int64_t expiresMs = 0;
        Vec3 cam {};
        Vec3 center {};
        bool hidden = false;
    };

    constexpr size_t cacheSize = 1024; // power of two, direct mapped, collisions simply overwrite

    int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }

    float sqDist(Vec3 const& a, Vec3 const& b) {
        float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return dx * dx + dy * dy + dz * dz;
    }

    // True when no sample point of the entity's bounding box has a clear line of sight to the camera.
    bool isOccluded(SDK::BlockSource* region, Vec3 const& cam, AABB box) {
        auto getOpaque = [region](int x, int y, int z) {
            if (y < -128 || y > 512) return false; // outside any real world height: treat as open
            return isOpaque(region->getBlock(x, y, z));
        };

        // Sample points: centre + 8 corners of the box shrunk by 15% so grazing the edge of a wall
        // still counts as visible (conservative towards rendering).
        Vec3 size = box.higher - box.lower;
        Vec3 lo { box.lower.x + size.x * 0.15f, box.lower.y + size.y * 0.15f, box.lower.z + size.z * 0.15f };
        Vec3 hi { box.higher.x - size.x * 0.15f, box.higher.y - size.y * 0.15f, box.higher.z - size.z * 0.15f };
        Vec3 c { (box.lower.x + box.higher.x) * 0.5f, (box.lower.y + box.higher.y) * 0.5f,
                 (box.lower.z + box.higher.z) * 0.5f };

        VoxelRay::P3 from { cam.x, cam.y, cam.z };
        auto visible = [&](float x, float y, float z) { return VoxelRay::isLineClear(from, { x, y, z }, getOpaque); };

        if (visible(c.x, c.y, c.z)) return false;
        for (int i = 0; i < 8; ++i) {
            float x = (i & 1) ? hi.x : lo.x;
            float y = (i & 2) ? hi.y : lo.y;
            float z = (i & 4) ? hi.z : lo.z;
            if (visible(x, y, z)) return false;
        }
        return true;
    }

    // Returns true when this render call should be skipped.
    bool shouldSkip(SDK::Actor* actor, RenderOptimizerState& st) {
        auto* ci = SDK::ClientInstance::get();
        if (!ci) return false;
        auto* lp = ci->getLocalPlayer();
        if (!lp) return false;
        if (actor == reinterpret_cast<SDK::Actor*>(lp)) return false; // never hide yourself
        if (!actor->stateVector || !actor->aabbShape) return false;

        auto* lr = ci->levelRenderer;
        auto* lrp = lr ? lr->getLevelRendererPlayer() : nullptr;
        if (!lrp) return false;

        Vec3 const cam = lrp->getOrigin(); // actual camera position (correct in 1st and 3rd person)
        AABB box = actor->getBoundingBox();
        Vec3 const center = box.getCenter();
        float const dist = cam.distance(center);
        if (!std::isfinite(dist)) return false;

        st.statSeen.fetch_add(1, std::memory_order_relaxed);

        float const alwaysRadius = st.alwaysRenderRadius.load(std::memory_order_relaxed);
        if (dist <= alwaysRadius) return false;

        bool const wantDistance = st.distanceCulling.load(std::memory_order_relaxed);
        bool const wantOcclusion = st.entityCulling.load(std::memory_order_relaxed);

        // Only classify the entity when a feature actually needs to know.
        bool isPlayer = false;
        bool isItem = false;
        if (wantDistance || wantOcclusion) {
            isPlayer = actor->isPlayer();
            isItem = !isPlayer && actor->isItem();
        }

        if (wantDistance && !isPlayer) {
            float const limit = isItem ? st.itemDistance.load(std::memory_order_relaxed)
                                       : st.entityDistance.load(std::memory_order_relaxed);
            if (dist > limit) {
                st.statCulledDistance.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }

        if (!wantOcclusion) return false;
        if (dist > st.maxCullDistance.load(std::memory_order_relaxed)) return false;
        if (isPlayer && dist <= st.keepPlayersRadius.load(std::memory_order_relaxed)) return false;

        thread_local std::array<CacheEntry, cacheSize> cache {};
        auto& entry = cache[(reinterpret_cast<uintptr_t>(actor) >> 4) & (cacheSize - 1)];

        int64_t const now = nowMs();
        // A cached verdict is reused only while it is fresh AND neither the camera nor the entity moved
        // meaningfully (0.4 blocks), so a target stepping out from behind cover is picked up immediately.
        constexpr float moveLimitSq = 0.4f * 0.4f;
        if (entry.actor == actor && now < entry.expiresMs && sqDist(entry.cam, cam) < moveLimitSq &&
            sqDist(entry.center, center) < moveLimitSq) {
            if (entry.hidden) st.statCulledOcclusion.fetch_add(1, std::memory_order_relaxed);
            return entry.hidden;
        }

        auto* region = ci->getRegion();
        if (!region) return false;

        st.statOcclusionTests.fetch_add(1, std::memory_order_relaxed);
        bool const hidden = isOccluded(region, cam, box);

        entry.actor = actor;
        entry.cam = cam;
        entry.center = center;
        entry.hidden = hidden;
        // Only "hidden" verdicts are reused over time; "visible" is re-verified next frame it is needed
        // cheaply by the same cache because position is unchanged, but expires immediately for safety.
        entry.expiresMs = now + (hidden ? st.recheckMs.load(std::memory_order_relaxed) : 0);

        if (hidden) st.statCulledOcclusion.fetch_add(1, std::memory_order_relaxed);
        return hidden;
    }
}

void ActorRenderHooks::ActorRenderDispatcher_render(SDK::ActorRenderDispatcher* self, SDK::BaseActorRenderContext* ctx,
                                                    SDK::Actor* actor, Vec3 const& a, Vec3 const& b, Vec2 const& rot,
                                                    bool flag) {
    auto& st = RenderOptimizerState::get();

    // Fast path: nothing enabled, or not inside the world render pass => behave exactly like vanilla.
    if (actor && st.worldRenderDepth.load(std::memory_order_relaxed) > 0 &&
        (st.entityCulling.load(std::memory_order_relaxed) || st.distanceCulling.load(std::memory_order_relaxed))) {
        if (shouldSkip(actor, st)) return;
    }

    renderHook->oFunc<decltype(&ActorRenderDispatcher_render)>()(self, ctx, actor, a, b, rot, flag);
}

ActorRenderHooks::ActorRenderHooks() {
    renderHook = addHook(Signatures::ActorRenderDispatcher_render.result, ActorRenderDispatcher_render,
                         "ActorRenderDispatcher::render");
}
