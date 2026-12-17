
#include "pch.h"
#include "TotemCounter.h"

#include "client/event/events/PacketReceiveEvent.h"
#include "client/event/events/RenderNameTagEvent.h"
#include "client/event/events/KeyUpdateEvent.h"

#include "mc/common/network/packet/ActorEventPacket.h"
#include "mc/common/client/game/ClientInstance.h"
#include "mc/common/world/level/Level.h"

#include <string>

TotemCounter::TotemCounter()
    : Module(
        "TotemCounter",
        L"Totem Counter",
        L"Counts individual player totem pops",
        HUD
    ) {

    addSetting(
        "clearKey",
        L"Clear All Keybind",
        L"Keybind to reset all player pop counts",
        clearKey
    );

    listen<PacketReceiveEvent>(
        (EventListenerFunc)&TotemCounter::onPacketReceive
    );

    listen<RenderNameTagEvent>(
        (EventListenerFunc)&TotemCounter::onRenderNameTag
    );

    listen<KeyUpdateEvent>(
        (EventListenerFunc)&TotemCounter::onKeyUpdate
    );
}

void TotemCounter::clearAll() {
    popCounts.clear();
}

void TotemCounter::onPacketReceive(Event& evG) {
    auto& ev = reinterpret_cast<PacketReceiveEvent&>(evG);
    auto pkt = ev.getPacket();

    if (!pkt || pkt->getID() != SDK::PacketID::ACTOR_EVENT)
        return;

    auto actorEvent =
        static_cast<SDK::ActorEventPacket*>(pkt);

    // Bedrock CONSUME_TOTEM actor event.
    if (static_cast<unsigned char>(actorEvent->eventID) != 65)
        return;

    auto client = SDK::ClientInstance::get();
    if (!client || !client->minecraft)
        return;

    auto localPlayer = client->getLocalPlayer();
    auto level = client->minecraft->getLevel();

    if (!localPlayer || !level)
        return;

    for (auto* actor : level->getRuntimeActorList()) {
        if (!actor || !actor->isPlayer())
            continue;

        if (actor == localPlayer)
            continue;

        if (actor->getRuntimeID() != actorEvent->runtimeID)
            continue;

        // Increment only this player's counter.
        popCounts[actor->getRuntimeID()]++;
        break;
    }
}

void TotemCounter::onRenderNameTag(Event& evG) {
    auto& ev = reinterpret_cast<RenderNameTagEvent&>(evG);

    std::string* tag = ev.getNametag();

    if (!tag || tag->empty())
        return;

    auto client = SDK::ClientInstance::get();

    if (!client || !client->minecraft)
        return;

    auto level = client->minecraft->getLevel();

    if (!level)
        return;

    for (auto* actor : level->getRuntimeActorList()) {
        if (!actor || !actor->isPlayer())
            continue;

        auto it = popCounts.find(actor->getRuntimeID());

        if (it == popCounts.end() || it->second <= 0)
            continue;

        std::string playerName = actor->getNameTag();

        if (playerName.empty())
            continue;

        // Match the actual player name tag.
        if (*tag != playerName)
            continue;

        int pops = it->second;

        std::string color;

        if (pops <= 10) {
            color = "§a"; // Green
        }
        else if (pops <= 15) {
            color = "§e"; // Yellow
        }
        else {
            color = "§c"; // Red
        }

        *tag += color + " -" + std::to_string(pops) + "§r";

        break;
    }
}

void TotemCounter::onKeyUpdate(Event& evG) {
    auto& ev = reinterpret_cast<KeyUpdateEvent&>(evG);

    if (ev.inUI() || !ev.isDown())
        return;

    int keybind = std::get<KeyValue>(clearKey).value;

    if (keybind == 0)
        return;

    if (ev.getKey() == keybind) {
        clearAll();
    }
}
