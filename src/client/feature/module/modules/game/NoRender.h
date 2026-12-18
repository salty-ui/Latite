#pragma once
#include "../../Module.h"
#include "client/feature/setting/Setting.h"

// NoRender
//
// Toggle on = stop rendering that thing. Every option here is backed by an event Latite already fires and
// that other modules already use (WeatherEvent, HideHandEvent, BobMovementEvent), so it needs no new hooks.
class NoRender : public Module {
public:
    NoRender();
    ~NoRender() override = default;

private:
    void onWeather(Event& ev);
    void onHideHand(Event& ev);
    void onBobMovement(Event& ev);

    ValueType noWeather = BoolValue(false);
    ValueType noHand = BoolValue(false);
    ValueType noViewBob = BoolValue(false);
};
