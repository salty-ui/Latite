#include "pch.h"
#include "ParticleAnimationDisabler.h"
#include "client/event/events/AfterEntityRenderEvent.h"

ParticleAnimationDisabler::ParticleAnimationDisabler()
    : Module("ParticleAnimationDisabler", L"Particle and Animation Disabler",
             L"Stops entities, players and dropped items from rendering. Use the included resource pack for "
             L"particles and block animations.",
             GAME) {
    addSetting("hideEntities", L"Hide entities", L"Don't render mobs and other entities", hideEntities);
    addSetting("hidePlayers", L"Hide players", L"Don't render other players", hidePlayers);
    addSetting("hideItems", L"Hide items", L"Don't render items on the floor", hideItems);

    listen<AfterRenderEntityEvent>((EventListenerFunc)&ParticleAnimationDisabler::onRenderEntity);
}

void ParticleAnimationDisabler::onRenderEntity(Event& evGeneric) {
    auto& ev = reinterpret_cast<AfterRenderEntityEvent&>(evGeneric);
    auto* ent = ev.getEntity();
    if (!ent) return;

    // never hide yourself (also keeps the inventory paper-doll working)
    if (ent == SDK::ClientInstance::get()->getLocalPlayer()) return;

    bool hide = false;
    if (ent->isPlayer()) hide = std::get<BoolValue>(hidePlayers);
    else if (ent->isItem()) hide = std::get<BoolValue>(hideItems);
    else hide = std::get<BoolValue>(hideEntities);

    if (hide) ev.setCancelled(true);
}
