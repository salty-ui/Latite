#include "pch.h"
#include "ACOPT.h"
#include "mc/common/world/level/block/BlockLegacy.h"
#include "mc/common/world/level/block/Block.h"
#include "mc/common/world/level/BlockSource.h"
#include "mc/common/world/level/HitResult.h"
#include "client/event/events/TickEvent.h"
#include <cmath>
#include <algorithm>

namespace {
    bool isCrystal(SDK::Actor* a) {
        if (!a) return false;
        auto name = a->getEntityTypeName();
        return name.find("ender_crystal") != std::string::npos || name.find("end_crystal") != std::string::npos;
    }

    bool isCrystalItem(SDK::ItemStack* s) {
        if (!s) return false;
        auto* item = s->getItem();
        if (!item) return false;
        return item->namespacedId.getString() == "minecraft:end_crystal";
    }

    std::string blockName(SDK::BlockSource* region, BlockPos const& pos) {
        auto* b = region->getBlock(pos);
        if (!b) return {};
        auto* t = b->getBlockType();
        return t ? t->namespacedId.getString() : std::string {};
    }

    bool isAir(SDK::BlockSource* region, BlockPos const& pos) { return blockName(region, pos) == "minecraft:air"; }

    BlockPos floorPos(Vec3 const& v) {
        return { (int)std::floor(v.x), (int)std::floor(v.y), (int)std::floor(v.z) };
    }
}

ACOPT::ACOPT()
    : Module("ACOPT", L"ACOPT", L"Places and breaks end crystals around nearby targets (private world testing)",
             GAME) {
    addSliderSetting("range", L"Range", L"Break range when Enhance destroy is off", breakRange, FloatValue(1.f),
                     FloatValue(10.f), FloatValue(1.f));
    addSliderSetting("crystalRange", L"Crystal range", L"Break crystals within this distance of a target",
                     crystalRange, FloatValue(1.f), FloatValue(15.f), FloatValue(1.f));
    addSliderSetting("placeRange", L"Place range", L"Search radius around a target for obsidian/bedrock",
                     placeRange, FloatValue(1.f), FloatValue(5.f), FloatValue(1.f));
    addSliderSetting("playerRange", L"Player range", L"Max distance to a target", playerRange, FloatValue(1.f),
                     FloatValue(10.f), FloatValue(1.f));
    addSetting("autoSelect", L"Auto select", L"Switch to crystals in your hotbar", autoSelect);
    addSetting("autoPlace", L"Auto place", L"Place crystals automatically", autoPlace);
    addSetting("enhancePlace", L"Enhance place", L"Place around targets instead of where you look", enhancePlace);
    addSetting("enhanceDestroy", L"Enhance destroy", L"Only break crystals near a target", enhanceDestroy);

    listen<TickEvent>((EventListenerFunc)&ACOPT::onTick);
}

void ACOPT::onEnable() {
    phase = 0;
    switched = false;
    targets.clear();
}

void ACOPT::onDisable() {
    // put the hotbar slot back if we were mid-cycle
    if (switched && prevSlot >= 0) {
        if (auto lp = SDK::ClientInstance::get()->getLocalPlayer(); lp && lp->supplies)
            lp->supplies->selectedSlot = prevSlot;
    }
    switched = false;
    phase = 0;
    targets.clear();
}

void ACOPT::findTargets(SDK::LocalPlayer* lp, SDK::Level* level) {
    targets.clear();
    float maxDist = std::get<FloatValue>(playerRange).value;
    for (auto* a : level->getRuntimeActorList()) {
        if (!a || a == lp) continue;
        if (isCrystal(a) || a->isItem() || a->isInvisible()) continue;
        if (!a->getAttributesComponent()) continue;
        auto hp = a->getHealth();
        if (!hp || *hp <= 0.f) continue;
        if (a->getPos().distance(lp->getPos()) <= maxDist) targets.push_back(a);
    }
}

void ACOPT::placeAround(SDK::LocalPlayer* lp, Vec3 const& around) {
    auto* region = SDK::ClientInstance::get()->getRegion();
    auto level = SDK::ClientInstance::get()->minecraft->getLevel();
    if (!region || !level || !lp->gameMode) return;

    int r = (int)std::get<FloatValue>(placeRange).value;
    float reach = 6.f; // vanilla-ish placement reach
    BlockPos center = floorPos(around);
    auto actors = level->getRuntimeActorList();

    bool found = false;
    BlockPos best {};
    float bestDist = 1e9f;

    for (int x = center.x - r; x <= center.x + r; x++)
        for (int z = center.z - r; z <= center.z + r; z++)
            for (int y = center.y - r; y <= center.y + r; y++) {
                BlockPos base { x, y, z };
                auto n = blockName(region, base);
                if (n != "minecraft:obsidian" && n != "minecraft:bedrock") continue;
                // crystal needs two blocks of air above the base
                if (!isAir(region, { x, y + 1, z }) || !isAir(region, { x, y + 2, z })) continue;

                // nothing standing in the space (check the space ABOVE the base block, not the base itself)
                bool obstructed = false;
                for (auto* a : actors) {
                    if (!a) continue;
                    AABB bb = a->getBoundingBox();
                    if (bb.higher.x > x && bb.lower.x < x + 1 && bb.higher.y > y + 1 && bb.lower.y < y + 3 &&
                        bb.higher.z > z && bb.lower.z < z + 1) {
                        obstructed = true;
                        break;
                    }
                }
                if (obstructed) continue;

                Vec3 c { x + 0.5f, y + 1.f, z + 0.5f };
                if (c.distance(lp->getPos()) > reach) continue;

                float d = c.distance(around);
                if (d < bestDist) {
                    bestDist = d;
                    best = base;
                    found = true;
                }
            }

    if (found) lp->gameMode->buildBlock(best, 1); // face 1 = top of the block
}

void ACOPT::breakCrystals(SDK::LocalPlayer* lp, SDK::Level* level) {
    bool enhanced = std::get<BoolValue>(enhanceDestroy);
    float range = enhanced ? std::get<FloatValue>(crystalRange).value : std::get<FloatValue>(breakRange).value;
    if (!lp->gameMode) return;

    for (auto* a : level->getRuntimeActorList()) {
        if (!isCrystal(a)) continue;
        auto const& cpos = a->getPos();
        if (enhanced) {
            bool nearTarget = std::any_of(targets.begin(), targets.end(),
                                    [&](SDK::Actor* t) { return cpos.distance(t->getPos()) < range; });
            if (!nearTarget) continue;
            if (cpos.distance(lp->getPos()) > 6.f) continue; // actual attack reach
        } else if (cpos.distance(lp->getPos()) >= range) {
            continue;
        }
        lp->gameMode->attack(a);
        lp->swing();
    }
}

void ACOPT::onTick(Event& evGeneric) {
    auto& ev = reinterpret_cast<TickEvent&>(evGeneric);
    auto* lp = SDK::ClientInstance::get()->getLocalPlayer();
    auto* level = ev.getLevel();
    if (!lp || !level || !lp->supplies || !lp->supplies->inventory) return;

    auto* inv = lp->supplies->inventory;
    phase++;

    switch (phase) {
    case 1: { // find targets, pick crystals
        findTargets(lp, level);
        if (std::get<BoolValue>(autoSelect)) {
            for (int n = 0; n < 9; n++) {
                if (isCrystalItem(inv->getItem(n))) {
                    if (n != lp->supplies->selectedSlot) {
                        prevSlot = lp->supplies->selectedSlot;
                        lp->supplies->selectedSlot = n;
                        switched = true;
                    }
                    break;
                }
            }
        }
        break;
    }
    case 2: { // place
        if (!std::get<BoolValue>(autoPlace)) break;
        if (!isCrystalItem(inv->getItem(lp->supplies->selectedSlot))) break;
        if (std::get<BoolValue>(enhancePlace)) {
            for (auto* t : targets) placeAround(lp, t->getPos());
        } else {
            auto* hit = level->getHitResult();
            if (hit && hit->hitType == SDK::HitType::BLOCK) lp->gameMode->buildBlock(hit->hitBlock, hit->face);
        }
        break;
    }
    case 3: { // restore slot
        if (switched && prevSlot >= 0) lp->supplies->selectedSlot = prevSlot;
        switched = false;
        break;
    }
    case 4: // break
        breakCrystals(lp, level);
        break;
    default:
        phase = 0;
        break;
    }
}
