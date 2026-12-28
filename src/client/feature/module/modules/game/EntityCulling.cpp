#include "pch.h"
#include "EntityCulling.h"

#include "client/event/events/AfterEntityRenderEvent.h"
#include <cmath>
#include <cstdlib>

EntityCulling::EntityCulling()
    : Module("EntityCulling", L"Entity Culling", L"Only draw players and entities near your chunk, for more FPS.",
             GAME) {
    addSetting("cullPlayers", L"Cull Players", L"Hide players outside the chunk radius.", cullPlayers);
    addSetting("cullEntities", L"Cull Entities", L"Hide other entities outside the chunk radius.", cullEntities);
    addSliderSetting("chunkRadius", L"Chunk Radius", L"0 = only your chunk, 1 = your chunk and the ones around it.",
                     chunkRadius, IntValue(0), IntValue(8), IntValue(1));

    listen<AfterRenderEntityEvent>(static_cast<EventListenerFunc>(&EntityCulling::onRenderEntity));
}

void EntityCulling::onRenderEntity(Event& evGeneric) {
    auto& ev = reinterpret_cast<AfterRenderEntityEvent&>(evGeneric);

    auto* ci = SDK::ClientInstance::get();
    if (!ci) return;
    auto* lp = ci->getLocalPlayer();
    auto* entity = ev.getEntity();
    if (!lp || !entity || entity == static_cast<SDK::Actor*>(lp)) return; // never hide yourself

    bool enabled = entity->isPlayer() ? std::get<BoolValue>(cullPlayers).value
                                      : std::get<BoolValue>(cullEntities).value;
    if (!enabled) return;

    auto chunkOf = [](float coord) { return static_cast<int>(std::floor(coord / 16.f)); };
    Vec3 const& mine = lp->getPos();
    Vec3 const& theirs = entity->getPos();
    int radius = std::get<IntValue>(chunkRadius).value;

    if (std::abs(chunkOf(theirs.x) - chunkOf(mine.x)) > radius ||
        std::abs(chunkOf(theirs.z) - chunkOf(mine.z)) > radius) {
        ev.setCancelled();
    }
}
