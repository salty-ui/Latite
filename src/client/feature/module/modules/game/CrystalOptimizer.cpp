#include "pch.h"
#include "CrystalOptimizer.h"

#include "client/event/events/ClickEvent.h"
#include "client/event/events/UpdateEvent.h"
#include "client/event/events/TickEvent.h"
#include "mc/common/world/level/Level.h"
#include "mc/common/world/level/HitResult.h"
#include "mc/common/world/level/BlockSource.h"
#include "mc/common/world/level/block/Block.h"
#include "mc/common/world/actor/Actor.h"
#include "mc/common/world/ItemStack.h"

CrystalOptimizer::CrystalOptimizer()
    : Module("CrystalOptimizer", L"Crystal Optimizer",
             L"Configurable crystal interaction timing and input assistance.", GAME) {
    breakMode.addEntry({ static_cast<int>(BreakMode::Crosshair), std::wstring(L"Crosshair"),
                         std::wstring(L"Only break the crystal under your crosshair.") });
    breakMode.addEntry({ static_cast<int>(BreakMode::Nearest), std::wstring(L"Nearest"),
                         std::wstring(L"Break the closest crystal inside the break range.") });

    placeMethod.addEntry({ static_cast<int>(PlaceMethod::BuildBlock), std::wstring(L"Build Block"),
                           std::wstring(L"Place through GameMode::buildBlock.") });
    placeMethod.addEntry({ static_cast<int>(PlaceMethod::UseItemOn), std::wstring(L"Use Item On"),
                           std::wstring(L"Place through GameMode::useItemOn with the held item.") });

    // Continuous placement
    addSetting("holdToPlace", L"Hold to Place", L"Keep placing crystals while right-click is held.", holdToPlace);
    addSliderSetting("holdPlaceSpeed", L"Hold-to-Place Speed",
                     L"Placement attempts per second while right-click is held.", holdPlaceSpeed, IntValue(1),
                     IntValue(50), IntValue(1), "holdToPlace"_istrue);
    addSetting("instantFirstPlace", L"Instant First Placement",
               L"Attempt the first placement on the first frame after the press instead of waiting for the hold speed.",
               instantFirstPlace, "holdToPlace"_istrue);

    // Placement timing
    addSliderSetting("placeInterval", L"Placement Interval",
                     L"Minimum time between any two placement attempts, in milliseconds.", placeInterval,
                     IntValue(0), IntValue(1000), IntValue(10));

    addEnumSetting("placeMethod", L"Place Method", L"Which game call performs the placement. Switch if one crashes.",
                   placeMethod);
    addSetting("runOnTick", L"Run On Game Tick",
               L"Run on the level tick (safer for game calls, max 20 actions/s) instead of every frame.", runOnTick);

    // Placement configuration
    addSliderSetting("placeRange", L"Placement Range", L"Maximum distance to the block a crystal is placed on.",
                     placeRange, FloatValue(1.f), FloatValue(10.f), FloatValue(0.25f));
    addSetting("requireValidBase", L"Valid Base Only", L"Only place on obsidian or bedrock.", requireValidBase);
    addSetting("topFaceOnly", L"Top Face Only", L"Only place when targeting the top face of a block.", topFaceOnly);
    addSetting("requireFreeSpace", L"Require Free Space", L"Only place when the two blocks above the base are air.",
               requireFreeSpace);

    // Crystal interaction
    addSetting("autoBreak", L"Auto Break", L"Automatically break End Crystals.", autoBreak);
    addEnumSetting("breakMode", L"Break Mode", L"Which crystal Auto Break targets.", breakMode,
                   "autoBreak"_istrue);
    addSliderSetting("breakInterval", L"Break Interval", L"Minimum time between break attempts, in milliseconds.",
                     breakInterval, IntValue(0), IntValue(1000), IntValue(10), "autoBreak"_istrue);
    addSliderSetting("breakRange", L"Break Range", L"Maximum distance to a crystal that can be broken.", breakRange,
                     FloatValue(1.f), FloatValue(10.f), FloatValue(0.25f), "autoBreak"_istrue);

    // Hotbar helper
    addSetting("autoSelect", L"Hotbar Helper", L"Select End Crystals in your hotbar while placing.", autoSelect);
    addSetting("restoreSlot", L"Restore Previous Slot", L"Return to the previously selected slot when you release.",
               restoreSlot, "autoSelect"_istrue);

    listen<ClickEvent>(static_cast<EventListenerFunc>(&CrystalOptimizer::onClick));
    listen<UpdateEvent>(static_cast<EventListenerFunc>(&CrystalOptimizer::onUpdate));
    listen<TickEvent>(static_cast<EventListenerFunc>(&CrystalOptimizer::onTick));
}

void CrystalOptimizer::onEnable() {
    resetState();
}

void CrystalOptimizer::onDisable() {
    if (auto* ci = SDK::ClientInstance::get()) {
        releaseRightHold(ci->getLocalPlayer());
    }
    resetState();
}

void CrystalOptimizer::resetState() {
    rightHeld = false;
    firstAttempt = true;
    previousSlot = -1;
    lastPlace = {};
    lastBreak = {};
}

// ---------------------------------------------------------------------------------------------------------------
// SDK adapter: everything below touches game internals. Verify this block after every Minecraft update.
// ---------------------------------------------------------------------------------------------------------------
namespace {
    bool nameContains(std::string const& haystack, char const* needle) {
        return haystack.find(needle) != std::string::npos;
    }

    bool isEndCrystalItem(SDK::ItemStack* stack) {
        if (!stack || stack->itemCount == 0) return false;
        auto* item = stack->getItem();
        if (!item) return false;
        return nameContains(item->namespacedId.getString(), "end_crystal");
    }

    int findCrystalSlot(SDK::LocalPlayer* lp) {
        auto* inv = lp->supplies ? lp->supplies->inventory : nullptr;
        if (!inv) return -1;
        for (int i = 0; i < 9; ++i) {
            if (isEndCrystalItem(inv->getItem(i))) return i;
        }
        return -1;
    }

    bool isHoldingCrystal(SDK::LocalPlayer* lp) {
        auto* inv = lp->supplies ? lp->supplies->inventory : nullptr;
        if (!inv) return false;
        return isEndCrystalItem(inv->getItem(lp->supplies->selectedSlot));
    }

    // NOTE: only writes the client-side slot. The server is normally told via a MobEquipment packet, which the
    // SDK does not define yet (see integration notes), so keep Hotbar Helper off on servers that validate it.
    void selectSlot(SDK::LocalPlayer* lp, int slot) {
        lp->supplies->selectedSlot = slot;
    }

    // Right-click on a block through the game's own paths.
    bool placeAt(SDK::LocalPlayer* lp, SDK::HitResult* hit, bool useItemOnPath) {
        if (!lp->gameMode) return false;
        if (useItemOnPath) {
            if (!lp->supplies || !lp->supplies->inventory) return false;
            auto* stack = lp->supplies->inventory->getItem(lp->supplies->selectedSlot);
            if (!stack) return false;
            lp->gameMode->useItemOn(stack, hit->hitBlock, static_cast<uint8_t>(hit->face), hit->hitPos, nullptr);
            return true;
        }
        return lp->gameMode->buildBlock(hit->hitBlock, static_cast<uint8_t>(hit->face));
    }

    // Attack through the game's own attack path.
    void attackActor(SDK::LocalPlayer* lp, SDK::Actor* actor) {
        if (!lp->gameMode) return;
        lp->gameMode->attack(actor);
        lp->swing();
    }

    bool isCrystalActor(SDK::Actor* actor) {
        auto name = actor->getEntityTypeName();
        return nameContains(name, "ender_crystal") || nameContains(name, "end_crystal");
    }

    std::string blockName(SDK::BlockSource* region, BlockPos const& pos) {
        auto* block = region->getBlock(pos);
        if (!block) return {};
        auto* legacy = block->getBlockType();
        return legacy ? legacy->name.getString() : std::string {};
    }
}
// ---------------------------------------------------------------------------------------------------------------

bool CrystalOptimizer::elapsed(Clock::time_point since, int ms) const {
    return Clock::now() - since >= std::chrono::milliseconds(ms);
}

void CrystalOptimizer::onClick(Event& evGeneric) {
    auto& ev = reinterpret_cast<ClickEvent&>(evGeneric);
    if (ev.getClickType() != ClickEvent::ClickType::Right) return;

    // Observe only: the original click is never cancelled, so vanilla behavior is untouched.
    if (ev.isDown() != 0) {
        rightHeld = true;
        firstAttempt = true;
    } else {
        rightHeld = false;
        if (auto* ci = SDK::ClientInstance::get()) restoreHotbar(ci->getLocalPlayer());
    }
}

void CrystalOptimizer::releaseRightHold(SDK::LocalPlayer* lp) {
    rightHeld = false;
    if (lp) restoreHotbar(lp);
}

void CrystalOptimizer::onUpdate(Event&) {
    if (std::get<BoolValue>(runOnTick).value) return;
    run();
}

void CrystalOptimizer::onTick(Event&) {
    if (!std::get<BoolValue>(runOnTick).value) return;
    run();
}

void CrystalOptimizer::run() {
    auto* ci = SDK::ClientInstance::get();
    if (!ci || !ci->minecraft || !ci->minecraftGame) return;

    auto* lp = ci->getLocalPlayer();
    auto* level = ci->minecraft->getLevel();
    if (!lp || !level) {
        resetState();
        return;
    }

    // Screens/menus open: never act, and drop a stale held state (the release is swallowed by the screen).
    if (!ci->minecraftGame->isCursorGrabbed()) {
        if (rightHeld) releaseRightHold(lp);
        return;
    }

    tickBreaking(lp, level);
    tickPlacement(lp, level);
}

void CrystalOptimizer::tickPlacement(SDK::LocalPlayer* lp, SDK::Level* level) {
    if (!std::get<BoolValue>(holdToPlace).value || !rightHeld) return;

    // Timing: the hold speed sets the repeat rate, the placement interval is a floor under every attempt.
    int holdGapMs = 1000 / std::max(1, std::get<IntValue>(holdPlaceSpeed).value);
    if (firstAttempt && std::get<BoolValue>(instantFirstPlace).value) holdGapMs = 0;
    int gapMs = std::max(holdGapMs, std::get<IntValue>(placeInterval).value);
    if (!elapsed(lastPlace, gapMs)) return;

    if (!prepareHotbar(lp)) return;

    auto* hit = level->getHitResult();
    if (!hit || !canPlaceAt(lp, hit)) return;

    lastPlace = Clock::now();
    firstAttempt = false;
    bool useItemOnPath = static_cast<PlaceMethod>(placeMethod.getSelectedKey()) == PlaceMethod::UseItemOn;
    placeAt(lp, hit, useItemOnPath);
}

bool CrystalOptimizer::prepareHotbar(SDK::LocalPlayer* lp) {
    if (isHoldingCrystal(lp)) return true;
    if (!std::get<BoolValue>(autoSelect).value) return false;

    int slot = findCrystalSlot(lp);
    if (slot < 0) return false;

    if (previousSlot < 0) previousSlot = lp->supplies->selectedSlot;
    selectSlot(lp, slot);
    return true;
}

void CrystalOptimizer::restoreHotbar(SDK::LocalPlayer* lp) {
    if (previousSlot < 0) return;
    int slot = previousSlot;
    previousSlot = -1;
    if (lp && lp->supplies && std::get<BoolValue>(restoreSlot).value) selectSlot(lp, slot);
}

bool CrystalOptimizer::canPlaceAt(SDK::LocalPlayer* lp, SDK::HitResult* hit) const {
    if (hit->hitType != SDK::HitType::BLOCK) return false;
    if (std::get<BoolValue>(topFaceOnly).value && hit->face != 1) return false;
    if (hit->start.distance(hit->hitPos) > std::get<FloatValue>(placeRange).value) return false;

    auto* region = SDK::ClientInstance::get()->getRegion();
    if (!region) return false;

    if (std::get<BoolValue>(requireValidBase).value) {
        auto base = blockName(region, hit->hitBlock);
        if (base != "obsidian" && base != "bedrock") return false;
    }

    if (std::get<BoolValue>(requireFreeSpace).value) {
        for (int dy = 1; dy <= 2; ++dy) {
            BlockPos above { hit->hitBlock.x, hit->hitBlock.y + dy, hit->hitBlock.z };
            if (blockName(region, above) != "air") return false;
        }
    }
    return true;
}

void CrystalOptimizer::tickBreaking(SDK::LocalPlayer* lp, SDK::Level* level) {
    if (!std::get<BoolValue>(autoBreak).value) return;
    if (!elapsed(lastBreak, std::get<IntValue>(breakInterval).value)) return;

    auto* hit = level->getHitResult();
    if (!hit) return;

    auto* target = findCrystalTarget(level, hit);
    if (!target) return;

    lastBreak = Clock::now();
    attackActor(lp, target);
}

SDK::Actor* CrystalOptimizer::findCrystalTarget(SDK::Level* level, SDK::HitResult* hit) const {
    float range = std::get<FloatValue>(breakRange).value;
    auto mode = static_cast<BreakMode>(breakMode.getSelectedKey());

    Vec3 origin = hit->start;
    Vec3 dir {};
    if (mode == BreakMode::Crosshair) {
        float len = hit->start.distance(hit->end);
        if (len < 0.0001f) return nullptr;
        dir = (hit->end - hit->start) * (1.f / len);
    }

    SDK::Actor* best = nullptr;
    float bestDist = range;
    for (auto* actor : level->getRuntimeActorList()) {
        if (!actor || !isCrystalActor(actor)) continue;

        AABB box = actor->getBoundingBox();
        float dist;
        if (mode == BreakMode::Crosshair) {
            auto t = box.intersectsRay(origin, dir, range);
            if (!t) continue;
            dist = *t;
        } else {
            dist = origin.distance(box.closestPoint(origin));
            if (dist > range) continue;
        }

        if (dist <= bestDist) {
            bestDist = dist;
            best = actor;
        }
    }
    return best;
}
