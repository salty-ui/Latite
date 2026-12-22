#include "pch.h"
#include "InteractionDelay.h"

#include <algorithm>
#include <string>

#include "client/event/events/ClickEvent.h"
#include "client/event/events/TickEvent.h"
#include "mc/common/world/level/Level.h"
#include "mc/common/world/level/HitResult.h"
#include "mc/common/world/level/block/Block.h"
#include "mc/common/world/level/BlockSource.h"
#include "mc/common/world/ItemStack.h"
#include "util/Logger.h"

namespace {
    constexpr int maxCharge = 4;
    constexpr int staleTicks = 20 * 120; // forget an anchor we haven't touched for two minutes

    std::string blockNameAt(SDK::BlockSource* region, int x, int y, int z) {
        auto* block = region->getBlock(x, y, z);
        if (!block) return {};
        auto* legacy = block->getBlockType();
        return legacy ? legacy->name.getString() : std::string {};
    }

    // Name of the item in the selected hotbar slot ("minecraft:glowstone"), empty when holding nothing.
    std::string heldItemName(SDK::LocalPlayer* lp) {
        if (!lp->supplies || !lp->supplies->inventory) return {};
        int slot = lp->supplies->selectedSlot;
        if (slot < 0 || slot > 8) return {};
        auto* stack = lp->supplies->inventory->getItem(slot);
        if (!stack || stack->itemCount == 0) return {};
        auto* item = stack->getItem();
        return item ? item->namespacedId.getString() : std::string {};
    }
}

InteractionDelay::InteractionDelay()
    : Module("InteractionDelay", L"Interaction Delay",
             L"Client-side Respawn Anchor optimizer: removes an exploded anchor on your screen right away.", GAME) {
    addSetting("predictExplosion", L"Predict Explosion",
               L"When you explode an anchor you charged, remove it on your screen immediately. Overworld only: turn "
               L"this off in the Nether and End.",
               predictExplosion);
    addSliderSetting("hideDelayTicks", L"Remove Delay (ticks)",
                     L"Game ticks to wait after your click before removing the anchor. 1 is safest, 0 may remove it "
                     L"before the game has processed your click.",
                     hideDelayTicks, IntValue(0), IntValue(3), IntValue(1), "predictExplosion"_istrue);
    addSetting("debugLog", L"Debug Log", L"Write a line to the Latite log for each charge counted and prediction made.",
               debugLog);

    listen<ClickEvent>(static_cast<EventListenerFunc>(&InteractionDelay::onClick));
    listen<TickEvent>(static_cast<EventListenerFunc>(&InteractionDelay::onTick));
}

void InteractionDelay::onEnable() {
    rightPressed = false;
    anchors.clear();
    pending.clear();
}

void InteractionDelay::onDisable() {
    rightPressed = false;
    anchors.clear();
    pending.clear();
}

void InteractionDelay::onClick(Event& evGeneric) {
    auto& ev = reinterpret_cast<ClickEvent&>(evGeneric);
    if (ev.getClickType() != ClickEvent::ClickType::Right) return;
    if (ev.isDown() != 0) rightPressed = true; // input thread: flag only, the click is never cancelled
}

InteractionDelay::Anchor* InteractionDelay::findAnchor(int x, int y, int z) {
    for (auto& a : anchors) {
        if (a.x == x && a.y == y && a.z == z) return &a;
    }
    return nullptr;
}

void InteractionDelay::dropStaleAnchors(int tick) {
    anchors.erase(std::remove_if(anchors.begin(), anchors.end(),
                                 [tick](Anchor const& a) {
                                     return tick - a.lastTick > staleTicks;
                                 }),
                  anchors.end());
}

void InteractionDelay::onTick(Event&) {
    int const tick = tickCounter.fetch_add(1) + 1;

    auto* ci = SDK::ClientInstance::get();
    if (!ci || !ci->minecraft) return;

    auto* lp = ci->getLocalPlayer();
    auto* level = ci->minecraft->getLevel();
    if (!lp || !level) {
        // not in a world: nothing we tracked exists any more
        anchors.clear();
        pending.clear();
        rightPressed = false;
        return;
    }

    if (rightPressed.exchange(false)) handleClick(lp, level, tick);

    runPredictions(tick);
    dropStaleAnchors(tick);
}

// A right-click happened. Work out whether it charged an anchor or exploded one.
void InteractionDelay::handleClick(SDK::LocalPlayer* lp, SDK::Level* level, int tick) {
    auto* hit = level->getHitResult();
    if (!hit || hit->hitType != SDK::HitType::BLOCK) return;

    auto* region = SDK::ClientInstance::get()->getRegion();
    if (!region) return;

    int const x = hit->hitBlock.x;
    int const y = hit->hitBlock.y;
    int const z = hit->hitBlock.z;
    if (blockNameAt(region, x, y, z) != "respawn_anchor") return;

    std::string const held = heldItemName(lp);

    if (held == "minecraft:glowstone") {
        // Charging. Count it ourselves, since the charge can't be read from the block.
        auto* a = findAnchor(x, y, z);
        if (!a) {
            anchors.push_back({ x, y, z, 0, tick });
            a = &anchors.back();
        }
        a->charge = std::min(maxCharge, a->charge + 1);
        a->lastTick = tick;
        if (std::get<BoolValue>(debugLog).value) {
            Logger::Info("[InteractionDelay] anchor {} {} {} charge now {}", x, y, z, a->charge);
        }
        return;
    }

    // Any other item on an anchor we charged = explosion (overworld).
    if (!std::get<BoolValue>(predictExplosion).value) return;
    auto* a = findAnchor(x, y, z);
    if (!a || a->charge < 1) return; // we never saw it charged: do nothing rather than guess

    Predict p;
    p.x = x;
    p.y = y;
    p.z = z;
    p.executeTick = tick + std::get<IntValue>(hideDelayTicks).value;
    pending.push_back(p);

    // It will be gone after the explosion, so stop tracking it.
    anchors.erase(std::remove_if(anchors.begin(), anchors.end(),
                                 [&](Anchor const& an) {
                                     return an.x == x && an.y == y && an.z == z;
                                 }),
                  anchors.end());
}

void InteractionDelay::runPredictions(int tick) {
    if (pending.empty()) return;

    auto* ci = SDK::ClientInstance::get();
    auto* region = ci ? ci->getRegion() : nullptr;
    if (!region) {
        pending.clear();
        return;
    }

    for (size_t i = 0; i < pending.size();) {
        auto const p = pending[i];
        if (tick < p.executeTick) {
            ++i;
            continue;
        }
        pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));

        // Still an anchor, and there is air right above it to copy the "air" block from? (An anchor needs air
        // above it to be exploded and used, and the air block object comes from the world itself.)
        if (blockNameAt(region, p.x, p.y, p.z) != "respawn_anchor") continue; // the server already removed it
        auto* air = region->getBlock(p.x, p.y + 1, p.z);
        if (!air || blockNameAt(region, p.x, p.y + 1, p.z) != "air") continue;

        // Same call the client makes when the server sends a block update (flags 3).
        BlockPos pos { p.x, p.y, p.z };
        region->setBlock(pos, *air, 3, nullptr, nullptr);

        if (std::get<BoolValue>(debugLog).value) {
            Logger::Info("[InteractionDelay] removed exploded anchor at {} {} {} on the client", p.x, p.y, p.z);
        }
    }
}
