#include "pch.h"
#include "CrystalRemover.h"

#include <algorithm>
#include <cmath>

#include "client/event/events/ClickEvent.h"
#include "client/event/events/TickEvent.h"
#include "mc/common/world/level/Level.h"
#include "mc/common/world/level/HitResult.h"
#include "mc/common/world/actor/Actor.h"
#include "util/Logger.h"

namespace {
    // How far below the world a hidden crystal is parked. Only Y changes, so it stays in the same chunk column
    // and the game's chunk bookkeeping for the entity is untouched when the server removes it.
    constexpr float parkDrop = 600.f;
    constexpr int msPerTick = 50;

    bool isUsableActor(SDK::Actor* actor) {
        return actor && actor->stateVector && actor->aabbShape;
    }
}

CrystalRemover::CrystalRemover()
    : Module("CrystalRemover", L"Crystal Remover",
             L"Hides an End Crystal on your screen the moment you hit it, without waiting for the server.", GAME) {
    addSetting("hideOnHit", L"Remove On Hit",
               L"Hide the End Crystal you hit right away (client-side only, the server is not told).", hideOnHit);
    addSliderSetting("reach", L"Hit Reach",
                     L"Only crystals within this distance along your crosshair count as hit.", reach, FloatValue(2.f),
                     FloatValue(8.f), FloatValue(0.25f), "hideOnHit"_istrue);
    addSliderSetting("hideDelayTicks", L"Hide Delay (ticks)",
                     L"Game ticks to wait after your click before hiding the crystal. 0 = same tick (can make the "
                     L"hit miss if the game hasn't processed it yet), 1 = safest.",
                     hideDelayTicks, IntValue(0), IntValue(3), IntValue(1), "hideOnHit"_istrue);
    addSliderSetting("restoreMs", L"Restore After",
                     L"If the server hasn't removed the crystal after this many ms, put it back.", restoreMs,
                     IntValue(200), IntValue(5000), IntValue(100), "hideOnHit"_istrue);
    addSliderSetting("crystalTypeId", L"Crystal Entity ID",
                     L"Entity type id treated as an End Crystal. Entities named ender_crystal/end_crystal always "
                     L"match too. 0 = match by name only.",
                     crystalTypeId, IntValue(0), IntValue(500), IntValue(1), "hideOnHit"_istrue);
    addSetting("debugLog", L"Debug Log", L"Write a line to the Latite log whenever a crystal is hidden or restored.",
               debugLog);

    listen<ClickEvent>(static_cast<EventListenerFunc>(&CrystalRemover::onClick));
    listen<TickEvent>(static_cast<EventListenerFunc>(&CrystalRemover::onTick));
}

void CrystalRemover::onEnable() {
    leftPressed = false;
    pending.clear();
    hidden.clear();
}

void CrystalRemover::onDisable() {
    // Put back anything still hidden so turning the module off never leaves an invisible crystal behind.
    if (auto* ci = SDK::ClientInstance::get()) {
        if (ci->minecraft) {
            if (auto* level = ci->minecraft->getLevel()) restoreAll(level);
        }
    }
    leftPressed = false;
    pending.clear();
    hidden.clear();
}

void CrystalRemover::onClick(Event& evGeneric) {
    auto& ev = reinterpret_cast<ClickEvent&>(evGeneric);
    if (ev.getClickType() != ClickEvent::ClickType::Left) return;
    if (ev.isDown() != 0) leftPressed = true; // input thread: flag only, the click is never cancelled
}

bool CrystalRemover::isHidden(uint64_t runtimeId) const {
    for (auto const& h : hidden) {
        if (h.runtimeId == runtimeId) return true;
    }
    return false;
}

void CrystalRemover::onTick(Event&) {
    int const tick = tickCounter.fetch_add(1) + 1;

    auto* ci = SDK::ClientInstance::get();
    if (!ci || !ci->minecraft) return;

    auto* lp = ci->getLocalPlayer();
    auto* level = ci->minecraft->getLevel();
    if (!lp || !level) {
        // Not in a world: any actor we hid no longer exists, so there is nothing to restore.
        pending.clear();
        hidden.clear();
        leftPressed = false;
        return;
    }

    if (std::get<BoolValue>(hideOnHit).value && leftPressed.exchange(false)) {
        findTarget(level);
        // findTarget schedules the hide; with a 0 delay it is due this very tick.
    } else {
        leftPressed = false;
    }

    // Hide whatever is due.
    if (!pending.empty()) {
        std::vector<SDK::Actor*> actors;
        bool needActors = false;
        for (auto const& p : pending) {
            if (tick >= p.hideAtTick) needActors = true;
        }
        if (needActors) actors = level->getRuntimeActorList();

        for (size_t i = 0; i < pending.size();) {
            if (tick < pending[i].hideAtTick) {
                ++i;
                continue;
            }
            for (auto* actor : actors) {
                if (!isUsableActor(actor)) continue;
                if (actor->getRuntimeID() != pending[i].runtimeId) continue;
                hide(actor, tick);
                break;
            }
            pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    updateHidden(level, tick);
}

// Works out which crystal the click landed on, and schedules it to be hidden.
void CrystalRemover::findTarget(SDK::Level* level) {
    auto* hit = level->getHitResult();
    if (!hit || hit->hitType != SDK::HitType::ENTITY) return; // the crosshair wasn't on an entity

    Vec3 origin = hit->start;
    float len = origin.distance(hit->end);
    if (len < 0.0001f) return;
    Vec3 dir = (hit->end - hit->start) * (1.f / len);
    float const hitDist = origin.distance(hit->hitPos);
    float const maxReach = std::get<FloatValue>(reach).value;
    int const typeId = std::get<IntValue>(crystalTypeId).value;

    SDK::Actor* best = nullptr;
    float bestT = 1e9f;
    for (auto* actor : level->getRuntimeActorList()) {
        if (!isUsableActor(actor)) continue;

        bool crystal = typeId != 0 && static_cast<int>(actor->getEntityTypeID()) == typeId;
        if (!crystal) {
            auto name = actor->getEntityTypeName();
            crystal = name.find("ender_crystal") != std::string::npos || name.find("end_crystal") != std::string::npos;
        }
        if (!crystal) continue;
        if (isHidden(actor->getRuntimeID())) continue;

        auto t = actor->getBoundingBox().intersectsRay(origin, dir, maxReach);
        if (!t) continue;
        // The game said the crosshair is on an entity at hitDist. Only a crystal at about that distance is the
        // one that was hit, so a crystal standing behind another mob is left alone.
        if (std::fabs(*t - hitDist) > 0.75f) continue;

        if (*t < bestT) {
            bestT = *t;
            best = actor;
        }
    }
    if (!best) return;

    Pending p;
    p.runtimeId = best->getRuntimeID();
    p.hideAtTick = tickCounter.load() + std::get<IntValue>(hideDelayTicks).value;
    pending.push_back(p);
}

void CrystalRemover::hide(SDK::Actor* actor, int tick) {
    if (!isUsableActor(actor)) return;

    Hidden h;
    h.runtimeId = actor->getRuntimeID();
    h.hiddenTick = tick;

    Vec3& pos = actor->getPos();
    Vec3& posOld = actor->getPosOld();
    AABB& box = actor->getBoundingBox();
    h.pos = pos;
    h.posOld = posOld;
    h.boxLower = box.lower;
    h.boxHigher = box.higher;

    // posOld = pos so the renderer has nothing to interpolate between (no streak across the screen).
    pos.y -= parkDrop;
    posOld = pos;
    box.lower.y -= parkDrop;
    box.higher.y -= parkDrop;

    hidden.push_back(h);
    if (std::get<BoolValue>(debugLog).value) {
        Logger::Info("[CrystalRemover] hid crystal {} at tick {}", h.runtimeId, tick);
    }
}

void CrystalRemover::updateHidden(SDK::Level* level, int tick) {
    if (hidden.empty()) return;

    auto actors = level->getRuntimeActorList();
    int const restoreTicks = std::max(1, (std::get<IntValue>(restoreMs).value + msPerTick - 1) / msPerTick);

    for (size_t i = 0; i < hidden.size();) {
        auto& h = hidden[i];

        SDK::Actor* found = nullptr;
        for (auto* actor : actors) {
            if (!isUsableActor(actor)) continue;
            if (actor->getRuntimeID() == h.runtimeId) {
                found = actor;
                break;
            }
        }

        if (!found) {
            // The server removed it: exactly what we were predicting.
            if (std::get<BoolValue>(debugLog).value) {
                Logger::Info("[CrystalRemover] server removed crystal {} after {} ticks", h.runtimeId,
                             tick - h.hiddenTick);
            }
            hidden.erase(hidden.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        if (tick - h.hiddenTick >= restoreTicks) {
            // Still alive: the hit didn't register. Put it back exactly as it was.
            found->getPos() = h.pos;
            found->getPosOld() = h.posOld;
            AABB& box = found->getBoundingBox();
            box.lower = h.boxLower;
            box.higher = h.boxHigher;
            if (std::get<BoolValue>(debugLog).value) {
                Logger::Info("[CrystalRemover] restored crystal {} (server never removed it)", h.runtimeId);
            }
            hidden.erase(hidden.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        // Keep it parked in case the game rewrote its position this tick.
        Vec3& pos = found->getPos();
        pos = h.pos;
        pos.y -= parkDrop;
        found->getPosOld() = pos;
        AABB& box = found->getBoundingBox();
        box.lower = h.boxLower;
        box.higher = h.boxHigher;
        box.lower.y -= parkDrop;
        box.higher.y -= parkDrop;
        ++i;
    }
}

void CrystalRemover::restoreAll(SDK::Level* level) {
    if (hidden.empty()) return;
    auto actors = level->getRuntimeActorList();
    for (auto const& h : hidden) {
        for (auto* actor : actors) {
            if (!isUsableActor(actor) || actor->getRuntimeID() != h.runtimeId) continue;
            actor->getPos() = h.pos;
            actor->getPosOld() = h.posOld;
            AABB& box = actor->getBoundingBox();
            box.lower = h.boxLower;
            box.higher = h.boxHigher;
            break;
        }
    }
}
