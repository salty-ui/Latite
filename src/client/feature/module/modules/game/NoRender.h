#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"

namespace SDK {
    class Actor;
    class Level;
}

// NoRender
//
// Toggle on = stop rendering that thing.
//
//   Weather                   WeatherEvent (already used by EnvironmentChanger).
//   HUD (experimental)        moves the vanilla hud_screen UI tree off screen, same technique MovableScoreboard uses.
//   Entities / Items /        (experimental) Latite has no working entity-render hook on this version, so these hide
//   Lightning                 the actor on YOUR client by parking it far below the world, the same way CrystalRemover
//                             hides a crystal. Parked actors can't be seen or targeted. Nothing is sent to the server.
//   Log HUD Control Names     diagnostic, so UI-based toggles (fire / portal overlay...) can be added with real names.
class NoRender : public Module {
public:
    NoRender();
    ~NoRender() override = default;

    void onDisable() override;

private:
    void onWeather(Event& ev);
    void onTick(Event& ev);
    void onRenderLayer(Event& ev);

    bool shouldHide(SDK::Actor* actor, SDK::Actor* localPlayer);
    void restoreAll(SDK::Level* level);

    ValueType noEntities = BoolValue(false);
    ValueType keepPlayers = BoolValue(true);
    ValueType keepCrystals = BoolValue(true);
    ValueType noItems = BoolValue(false);
    ValueType noHud = BoolValue(false);
    ValueType noWeather = BoolValue(false);
    ValueType noLightning = BoolValue(false);
    ValueType logControls = BoolValue(false);

    bool hadParked = false; // true once we may have parked something, so toggling off restores it
    bool dumped = false;    // the control list is written once per time the toggle is switched on
};
