#pragma once
#include <cmath>
#include <limits>

// Pure, dependency-free voxel line-of-sight test (Amanatides & Woo grid traversal).
// Kept separate from any game code so it can be unit tested on its own.
namespace VoxelRay {
    struct P3 {
        float x, y, z;
    };

    // Returns true when the segment from -> to reaches the voxel containing `to` without crossing an
    // opaque voxel. Neither the start voxel (camera) nor the end voxel (target) is tested, so a target
    // partially inside a block never counts as hidden by that block. If the step budget runs out the
    // result is "clear", so every failure mode errs on the side of rendering the entity.
    template<typename IsOpaque>
    inline bool isLineClear(P3 from, P3 to, IsOpaque&& isOpaque, int maxSteps = 256) {
        if (!std::isfinite(from.x) || !std::isfinite(from.y) || !std::isfinite(from.z) || !std::isfinite(to.x) ||
            !std::isfinite(to.y) || !std::isfinite(to.z)) {
            return true;
        }

        const float dx = to.x - from.x;
        const float dy = to.y - from.y;
        const float dz = to.z - from.z;

        int x = static_cast<int>(std::floor(from.x));
        int y = static_cast<int>(std::floor(from.y));
        int z = static_cast<int>(std::floor(from.z));
        const int ex = static_cast<int>(std::floor(to.x));
        const int ey = static_cast<int>(std::floor(to.y));
        const int ez = static_cast<int>(std::floor(to.z));

        if (x == ex && y == ey && z == ez) return true;

        const int sx = dx > 0.f ? 1 : (dx < 0.f ? -1 : 0);
        const int sy = dy > 0.f ? 1 : (dy < 0.f ? -1 : 0);
        const int sz = dz > 0.f ? 1 : (dz < 0.f ? -1 : 0);

        constexpr float inf = std::numeric_limits<float>::infinity();
        // Parametric t in [0, 1] along the segment.
        const float tDx = sx != 0 ? 1.f / std::fabs(dx) : inf;
        const float tDy = sy != 0 ? 1.f / std::fabs(dy) : inf;
        const float tDz = sz != 0 ? 1.f / std::fabs(dz) : inf;

        float tMx = sx > 0 ? (static_cast<float>(x) + 1.f - from.x) * tDx
                           : (sx < 0 ? (from.x - static_cast<float>(x)) * tDx : inf);
        float tMy = sy > 0 ? (static_cast<float>(y) + 1.f - from.y) * tDy
                           : (sy < 0 ? (from.y - static_cast<float>(y)) * tDy : inf);
        float tMz = sz > 0 ? (static_cast<float>(z) + 1.f - from.z) * tDz
                           : (sz < 0 ? (from.z - static_cast<float>(z)) * tDz : inf);

        for (int i = 0; i < maxSteps; ++i) {
            if (tMx <= tMy && tMx <= tMz) {
                if (tMx > 1.f) return true;
                x += sx;
                tMx += tDx;
            } else if (tMy <= tMz) {
                if (tMy > 1.f) return true;
                y += sy;
                tMy += tDy;
            } else {
                if (tMz > 1.f) return true;
                z += sz;
                tMz += tDz;
            }

            if (x == ex && y == ey && z == ez) return true;
            if (isOpaque(x, y, z)) return false;
        }
        return true;
    }
}
