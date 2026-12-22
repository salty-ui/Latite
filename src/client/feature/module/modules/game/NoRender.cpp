#include "pch.h"
#include "NoRender.h"

#include <string>

#include "client/event/events/WeatherEvent.h"
#include "client/event/events/TickEvent.h"
#include "client/event/events/RenderLayerEvent.h"
#include "mc/common/world/level/Level.h"
#include "mc/common/world/actor/Actor.h"
#include "mc/common/client/gui/controls/VisualTree.h"
#include "mc/common/client/gui/controls/UIControl.h"
#include "util/Logger.h"

namespace {
    // Parked actors sit this far below the world. Only Y changes, so the actor stays in the same chunk column
    // and the game's chunk bookkeeping for it is untouched. Real positions never get anywhere near this.
    constexpr float parkDrop = 5000.f;
    constexpr float parkedBelow = -2500.f;
    constexpr uint32_t endCrystalTypeId = 71;

    bool isUsableActor(SDK::Actor* actor) {
        return actor && actor->stateVector && actor->aabbShape;
    }

    bool isParked(SDK::Actor* actor) {
        return actor->getPos().y < parkedBelow;
    }

    // Each step only acts if that part is not already parked, so calling it every tick is harmless.
    void park(SDK::Actor* actor) {
        Vec3& pos = actor->getPos();
        if (pos.y > parkedBelow) pos.y -= parkDrop;
        actor->getPosOld() = pos; // nothing to interpolate between, so no streak across the screen

        AABB& box = actor->getBoundingBox();
        if (box.lower.y > parkedBelow) {
            box.lower.y -= parkDrop;
            box.higher.y -= parkDrop;
        }
    }

    void unpark(SDK::Actor* actor) {
        Vec3& pos = actor->getPos();
        if (pos.y < parkedBelow) pos.y += parkDrop;
        actor->getPosOld() = pos;

        AABB& box = actor->getBoundingBox();
        if (box.lower.y < parkedBelow) {
            box.lower.y += parkDrop;
            box.higher.y += parkDrop;
        }
    }

    bool nameContains(std::string const& haystack, char const* needle) {
        return haystack.find(needle) != std::string::npos;
    }
}

NoRender::NoRender()
    : Module("NoRender", L"NoRender", L"Choose what the game stops rendering.", GAME) {
    addSetting("noEntities", L"Entities (experimental)",
               L"Hide mobs, animals and other entities by moving them out of your view. They can't be targeted "
               L"while hidden. Items and lightning have their own switches.",
               noEntities);
    addSetting("keepPlayers", L"Keep Players Visible", L"Entities switch leaves other players visible.", keepPlayers,
               "noEntities"_istrue);
    addSetting("keepCrystals", L"Keep End Crystals Visible", L"Entities switch leaves End Crystals visible.",
               keepCrystals, "noEntities"_istrue);
    addSetting("noItems", L"Items (experimental)", L"Hide dropped items and other item entities.", noItems);
    addSetting("noHud", L"HUD (experimental)",
               L"Moves the whole vanilla HUD off screen. Latite HUD modules are not affected.", noHud);
    addSetting("noWeather", L"Weather", L"Don't render rain and snow.", noWeather);
    addSetting("noLightning", L"Lightning (experimental)", L"Hide lightning bolts.", noLightning);
    addSetting("logControls", L"Log HUD Control Names",
               L"Diagnostic. Writes the names of the HUD's UI controls to the Latite log (once per time you turn "
               L"this on), so more toggles can be added.",
               logControls);

    listen<WeatherEvent>(static_cast<EventListenerFunc>(&NoRender::onWeather));
    listen<TickEvent>(static_cast<EventListenerFunc>(&NoRender::onTick));
    listen<RenderLayerEvent>(static_cast<EventListenerFunc>(&NoRender::onRenderLayer));
}

void NoRender::onDisable() {
    if (auto* ci = SDK::ClientInstance::get()) {
        if (ci->minecraft) {
            if (auto* level = ci->minecraft->getLevel()) restoreAll(level);
        }
    }
    hadParked = false;
    dumped = false;
}

void NoRender::onWeather(Event& evG) {
    auto& ev = reinterpret_cast<WeatherEvent&>(evG);
    if (std::get<BoolValue>(noWeather).value) ev.setShowWeather(false);
}

bool NoRender::shouldHide(SDK::Actor* actor, SDK::Actor* localPlayer) {
    if (actor == localPlayer) return false; // never hide yourself

    bool const player = actor->isPlayer();
    bool const item = !player && actor->isItem();

    if (item) return std::get<BoolValue>(noItems).value;
    if (player) return std::get<BoolValue>(noEntities).value && !std::get<BoolValue>(keepPlayers).value;

    bool const wantEntities = std::get<BoolValue>(noEntities).value;
    bool const wantLightning = std::get<BoolValue>(noLightning).value;
    if (!wantEntities && !wantLightning) return false;

    // Only look the name up for the actors that need it (not players, not items).
    std::string const name = actor->getEntityTypeName();
    if (nameContains(name, "lightning_bolt")) return wantLightning;
    if (!wantEntities) return false;

    bool const crystal = actor->getEntityTypeID() == endCrystalTypeId || nameContains(name, "ender_crystal") ||
                         nameContains(name, "end_crystal");
    if (crystal && std::get<BoolValue>(keepCrystals).value) return false;
    return true;
}

void NoRender::restoreAll(SDK::Level* level) {
    for (auto* actor : level->getRuntimeActorList()) {
        if (!isUsableActor(actor)) continue;
        if (isParked(actor)) unpark(actor);
    }
}

void NoRender::onTick(Event&) {
    auto* ci = SDK::ClientInstance::get();
    if (!ci || !ci->minecraft) return;

    auto* lp = ci->getLocalPlayer();
    auto* level = ci->minecraft->getLevel();
    if (!lp || !level) {
        hadParked = false; // not in a world: whatever was parked no longer exists
        return;
    }

    bool const any = std::get<BoolValue>(noEntities).value || std::get<BoolValue>(noItems).value ||
                     std::get<BoolValue>(noLightning).value;
    if (!any) {
        if (hadParked) {
            restoreAll(level);
            hadParked = false;
        }
        return;
    }
    hadParked = true;

    auto* self = reinterpret_cast<SDK::Actor*>(lp);
    for (auto* actor : level->getRuntimeActorList()) {
        if (!isUsableActor(actor)) continue;

        if (shouldHide(actor, self)) {
            park(actor);
        } else if (isParked(actor)) {
            unpark(actor); // that switch was turned off, bring it back
        }
    }
}

void NoRender::onRenderLayer(Event& evG) {
    auto& ev = reinterpret_cast<RenderLayerEvent&>(evG);
    auto* view = ev.getScreenView();
    if (!view || !view->visualTree || !view->visualTree->rootControl) return;

    auto&& root = view->visualTree->rootControl;
    if (root->name != "hud_screen") return;

    if (std::get<BoolValue>(noHud).value) {
        // Same technique MovableScoreboard uses: put the control off screen, then let every descendant
        // recompute its position from its parent. Re-applied every frame so the layout can't bring it back.
        root->position = { -100000.f, -100000.f };
        root->getDescendants([](std::shared_ptr<SDK::UIControl> control) {
            control->updatePos();
        });
    }

    if (std::get<BoolValue>(logControls).value) {
        if (!dumped) {
            dumped = true;
            int count = 0;
            root->getDescendants([&count](std::shared_ptr<SDK::UIControl> control) {
                if (count >= 600 || control->name.empty()) return;
                std::string parentName = control->parent ? control->parent->name : std::string {};
                Logger::Info("[NoRender] control: {}  (parent: {})", control->name, parentName);
                ++count;
            });
            Logger::Info("[NoRender] logged {} HUD controls", count);
        }
    } else {
        dumped = false;
    }
}
