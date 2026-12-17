#include "pch.h"
#include "COPT.h"

#include <algorithm>
#include <cmath>

#include "client/event/events/ClickEvent.h"
#include "client/event/events/KeyUpdateEvent.h"
#include "client/event/events/TickEvent.h"
#include "mc/common/world/level/Level.h"
#include "mc/common/world/level/HitResult.h"
#include "mc/common/world/level/BlockSource.h"
#include "mc/common/world/level/block/Block.h"
#include "mc/common/world/actor/Actor.h"
#include "mc/common/world/ItemStack.h"

namespace {
    constexpr int msPerTick = 50;
    constexpr uint32_t endCrystalTypeId = 71; // legacy ActorType::EnderCrystal; name check below is the fallback

    int msToTicks(int ms) { return std::max(0, (ms + msPerTick - 1) / msPerTick); }
}

COPT::COPT()
    : Module("COPT", L"COPT",
             L"Configurable crystal interaction timing and input assistance.", GAME) {
    breakMode.addEntry({ static_cast<int>(BreakMode::Crosshair), std::wstring(L"Crosshair"),
                         std::wstring(L"Only break the crystal under your crosshair.") });
    breakMode.addEntry({ static_cast<int>(BreakMode::Nearest), std::wstring(L"Nearest"),
                         std::wstring(L"Break the closest crystal inside the break range.") });
    placeMethod.addEntry({ static_cast<int>(PlaceMethod::BuildBlock), std::wstring(L"Build Block"),
                           std::wstring(L"Place through GameMode::buildBlock.") });
    placeMethod.addEntry({ static_cast<int>(PlaceMethod::UseItemOn), std::wstring(L"Use Item On"),
                           std::wstring(L"Place through GameMode::useItemOn with the held item.") });

    addSetting("crystalBindKey1", L"Crystal Bind 1",
               L"COPT arms when this key is pressed. Set to any key, not just 1-9.", crystalBindKey1);
    addSetting("crystalBindKey2", L"Crystal Bind 2",
               L"A second key that also arms COPT. Leave unbound if you only use one.", crystalBindKey2);
    for (int i = 0; i < otherSlotCount; ++i) {
        addSetting("otherSlotKey" + std::to_string(i + 1), L"Other Slot Bind " + std::to_wstring(i + 1),
                   L"Pressing this key disarms COPT. Set this to each of your other hotbar slot keys so COPT "
                   L"knows when you've switched away from your crystals. Leave unbound to ignore.",
                   otherSlotKeys[i]);
    }

    // Continuous placement
    addSetting("holdToPlace", L"Hold to Place", L"Keep placing crystals while right-click is held.", holdToPlace);
    addSliderSetting("clickDelayMs", L"Click Delay",
                     L"Time between placement attempts while right-click is held, in milliseconds. Rounded up to "
                     L"the nearest game tick (50ms), since the game can't act faster than that.",
                     clickDelayMs, IntValue(1), IntValue(300), IntValue(1), "holdToPlace"_istrue);
    addSetting("instantFirstPlace", L"Instant First Placement",
               L"Attempt the first placement right after the press instead of waiting a full click-delay step.",
               instantFirstPlace, "holdToPlace"_istrue);
    addSliderSetting("firstPlaceDelayMs", L"First Placement Delay",
                     L"Small delay (ms) before the very first placement attempt after the press.", firstPlaceDelayMs,
                     IntValue(0), IntValue(200), IntValue(5), "holdToPlace"_istrue);
    addEnumSetting("placeMethod", L"Place Method", L"Which game call performs the placement.", placeMethod);
    addSetting("skipOccupied", L"Skip Occupied Spots",
               L"Don't try to place where an End Crystal already exists. Avoids wasted attempts.", skipOccupied);

    // Placement configuration
    addSliderSetting("placeRange", L"Placement Range", L"Maximum distance to the block a crystal is placed on.",
                     placeRange, FloatValue(1.f), FloatValue(10.f), FloatValue(0.25f));
    addSetting("requireValidBase", L"Valid Base Only", L"Only place on obsidian or bedrock.", requireValidBase);
    addSetting("topFaceOnly", L"Top Face Only", L"Only place when targeting the top face of a block.", topFaceOnly);
    addSetting("requireFreeSpace", L"Require Free Space", L"Only place when the two blocks above the base are air.",
               requireFreeSpace);

    // Crystal interaction
    addSetting("autoBreak", L"Auto Break", L"Automatically break End Crystals.", autoBreak);
    addEnumSetting("breakMode", L"Break Mode", L"Which crystal Auto Break targets.", breakMode, "autoBreak"_istrue);
    addSliderSetting("breakInterval", L"Break Interval",
                     L"Minimum time between break attempts, in milliseconds (rounded up to game ticks).", breakInterval,
                     IntValue(0), IntValue(1000), IntValue(10), "autoBreak"_istrue);
    addSliderSetting("breakRange", L"Break Range", L"Maximum distance to a crystal that can be broken.", breakRange,
                     FloatValue(1.f), FloatValue(10.f), FloatValue(0.25f), "autoBreak"_istrue);

    // Hotbar helper
    addSetting("autoSelect", L"Hotbar Helper", L"Select End Crystals in your hotbar while placing.", autoSelect);
    addSetting("restoreSlot", L"Restore Previous Slot", L"Return to the previously selected slot when you release.",
               restoreSlot, "autoSelect"_istrue);

    listen<ClickEvent>(static_cast<EventListenerFunc>(&COPT::onClick));
    listen<KeyUpdateEvent>(static_cast<EventListenerFunc>(&COPT::onKeyUpdate));
    listen<TickEvent>(static_cast<EventListenerFunc>(&COPT::onTick));
}

void COPT::onEnable() {
    resetState();
}

void COPT::onDisable() {
    if (auto* ci = SDK::ClientInstance::get()) restoreHotbar(ci->getLocalPlayer());
    resetState();
}

void COPT::resetState() {
    armed = false;
    rightHeld = false;
    firstAttempt = true;
    restorePending = false;
    pressTick = 0;
    previousSlot = -1;
    lastPlaceTick = -1000;
    lastBreakTick = -1000;
    lastBreakTarget = 0;
    lastBreakTargetTick = -1000;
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
        int slot = lp->supplies->selectedSlot;
        if (slot < 0 || slot > 8) return false;
        return isEndCrystalItem(inv->getItem(slot));
    }

    // NOTE: only writes the client-side slot; no MobEquipment packet is sent (the SDK has none).
    void selectSlot(SDK::LocalPlayer* lp, int slot) {
        if (!lp->supplies || slot < 0 || slot > 8) return;
        lp->supplies->selectedSlot = slot;
    }

    bool placeAt(SDK::LocalPlayer* lp, SDK::HitResult* hit, bool useItemOnPath) {
        if (!lp->gameMode) return false;
        if (useItemOnPath) {
            if (!lp->supplies || !lp->supplies->inventory) return false;
            int slot = lp->supplies->selectedSlot;
            if (slot < 0 || slot > 8) return false;
            auto* stack = lp->supplies->inventory->getItem(slot);
            if (!stack) return false;
            lp->gameMode->useItemOn(stack, hit->hitBlock, static_cast<uint8_t>(hit->face), hit->hitPos, nullptr);
            return true;
        }
        return lp->gameMode->buildBlock(hit->hitBlock, static_cast<uint8_t>(hit->face));
    }

    // Same order Latite's own scripting API uses: swing, then attack.
    void attackActor(SDK::LocalPlayer* lp, SDK::Actor* actor) {
        if (!lp->gameMode) return;
        reinterpret_cast<SDK::Actor*>(lp)->swing();
        lp->gameMode->attack(actor);
    }

    // Cheap structural checks first so a half-initialised or special actor can never be dereferenced.
    bool isUsableActor(SDK::Actor* actor) {
        return actor && actor->stateVector && actor->aabbShape;
    }

    bool isCrystalActor(SDK::Actor* actor) {
        if (actor->getEntityTypeID() == endCrystalTypeId) return true;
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

// Any digit-row hotbar key, 1-9 (same VK codes as their ASCII digits on Windows).
void COPT::onKeyUpdate(Event& evGeneric) {
    auto& ev = reinterpret_cast<KeyUpdateEvent&>(evGeneric);
    if (!ev.isDown() || ev.inUI()) return;

    int key = ev.getKey();
    int bind1 = std::get<KeyValue>(crystalBindKey1).getInt();
    int bind2 = std::get<KeyValue>(crystalBindKey2).getInt();

    // KeyValue(0) means "unbound": never matches a real key press, so an unset slot is simply ignored.
    if (key != 0 && (key == bind1 || key == bind2)) {
        armed = true;
        return;
    }
    for (int i = 0; i < otherSlotCount; ++i) {
        int otherKey = std::get<KeyValue>(otherSlotKeys[i]).getInt();
        if (otherKey != 0 && key == otherKey) {
            armed = false;
            return;
        }
    }
}

void COPT::onClick(Event& evGeneric) {
    auto& ev = reinterpret_cast<ClickEvent&>(evGeneric);
    if (ev.getClickType() != ClickEvent::ClickType::Right) return;

    // Input thread: set flags only. The click is never cancelled and no game function is called from here.
    if (ev.isDown() != 0) {
        pressTime = Clock::now();
        pressTick = tickCounter.load();
        firstAttempt = true;
        rightHeld = true;
    } else {
        rightHeld = false;
        restorePending = true; // the next tick restores the hotbar slot
    }
}

void COPT::onTick(Event&) {
    tickCounter.fetch_add(1);

    auto* ci = SDK::ClientInstance::get();
    if (!ci || !ci->minecraft || !ci->minecraftGame) return;

    auto* lp = ci->getLocalPlayer();
    auto* level = ci->minecraft->getLevel();
    if (!lp || !level) {
        resetState();
        return;
    }

    if (restorePending.exchange(false)) restoreHotbar(lp);

    // Screens/menus open: never act, and drop a stale held state (the release is swallowed by the screen).
    if (!ci->minecraftGame->isCursorGrabbed()) {
        if (rightHeld.exchange(false)) restoreHotbar(lp);
        return;
    }

    tickBreaking(lp, level);
    tickPlacement(lp, level);
}

void COPT::restoreHotbar(SDK::LocalPlayer* lp) {
    if (previousSlot < 0) return;
    int slot = previousSlot;
    previousSlot = -1;
    if (lp && lp->supplies && std::get<BoolValue>(restoreSlot).value) selectSlot(lp, slot);
}

bool COPT::prepareHotbar(SDK::LocalPlayer* lp) {
    if (isHoldingCrystal(lp)) return true;
    if (!std::get<BoolValue>(autoSelect).value) return false;

    int slot = findCrystalSlot(lp);
    if (slot < 0) return false;

    if (previousSlot < 0 && lp->supplies) previousSlot = lp->supplies->selectedSlot;
    selectSlot(lp, slot);
    return true;
}

void COPT::tickPlacement(SDK::LocalPlayer* lp, SDK::Level* level) {
    if (!armed.load()) return;
    if (!std::get<BoolValue>(holdToPlace).value || !rightHeld.load()) return;

    int const now = tickCounter.load();
    int const clickDelay = std::clamp(std::get<IntValue>(clickDelayMs).value, 1, 300);
    int const holdGapTicks = msToTicks(clickDelay); // at least 1 tick: the game can't act faster than that

    // Never more than one attempt per tick.
    if (now - lastPlaceTick < 1) return;

    if (firstAttempt.load()) {
        if (std::get<BoolValue>(instantFirstPlace).value) {
            auto sincePress = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - pressTime).count();
            if (sincePress < std::get<IntValue>(firstPlaceDelayMs).value) return;
        } else if (now - pressTick.load() < holdGapTicks) {
            return;
        }
    } else if (now - lastPlaceTick < holdGapTicks) {
        return;
    }

    if (!prepareHotbar(lp)) return;

    auto* hit = level->getHitResult();
    if (!hit || !canPlaceAt(lp, hit)) return;
    if (std::get<BoolValue>(skipOccupied).value && crystalOccupies(level, hit)) return;

    lastPlaceTick = now;
    firstAttempt = false;
    bool useItemOnPath = static_cast<PlaceMethod>(placeMethod.getSelectedKey()) == PlaceMethod::UseItemOn;
    placeAt(lp, hit, useItemOnPath);
}

bool COPT::canPlaceAt(SDK::LocalPlayer* lp, SDK::HitResult* hit) const {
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

// True when an End Crystal already stands on the block we are about to place on.
bool COPT::crystalOccupies(SDK::Level* level, SDK::HitResult* hit) const {
    float cx = static_cast<float>(hit->hitBlock.x) + 0.5f;
    float cz = static_cast<float>(hit->hitBlock.z) + 0.5f;
    float baseY = static_cast<float>(hit->hitBlock.y);

    for (auto* actor : level->getRuntimeActorList()) {
        if (!isUsableActor(actor) || !isCrystalActor(actor)) continue;
        Vec3 p = actor->getPos();
        if (std::fabs(p.x - cx) < 0.9f && std::fabs(p.z - cz) < 0.9f && p.y > baseY && p.y < baseY + 3.f) return true;
    }
    return false;
}

// Breaks a crystal the same way a player's left-click attack does: GameMode::attack + a swing, the same
// call Latite's own scripting API uses for attacks. No separate "click" event is simulated; this calls the
// game's attack path directly, which is what a left click on an entity ultimately triggers.
void COPT::tickBreaking(SDK::LocalPlayer* lp, SDK::Level* level) {
    if (!armed.load()) return;
    if (!std::get<BoolValue>(autoBreak).value) return;

    int const now = tickCounter.load();
    int const intervalTicks = std::max(1, msToTicks(std::get<IntValue>(breakInterval).value));
    if (now - lastBreakTick < intervalTicks) return;

    auto* hit = level->getHitResult();
    if (!hit) return;

    auto* target = findCrystalTarget(level, hit);
    if (!target) return;

    // Don't hit the same crystal again while the previous hit is still being processed.
    uint64_t id = target->getRuntimeID();
    if (id == lastBreakTarget && now - lastBreakTargetTick < 3) return;

    lastBreakTick = now;
    lastBreakTarget = id;
    lastBreakTargetTick = now;
    attackActor(lp, target);
}

SDK::Actor* COPT::findCrystalTarget(SDK::Level* level, SDK::HitResult* hit) const {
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
        if (!isUsableActor(actor) || !isCrystalActor(actor)) continue;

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
