#include "pch.h"
#include "NoRender.h"

#include "client/event/events/WeatherEvent.h"
#include "client/event/events/HideHandEvent.h"
#include "client/event/events/BobMovementEvent.h"

NoRender::NoRender()
    : Module("NoRender", L"NoRender", L"Choose what the game stops rendering.", GAME) {
    addSetting("noWeather", L"Weather", L"Don't render rain and snow.", noWeather);
    addSetting("noHand", L"Hand", L"Don't render your hand and held item in first person.", noHand);
    addSetting("noViewBob", L"View Bobbing", L"Disable the camera bobbing while you move.", noViewBob);

    listen<WeatherEvent>(static_cast<EventListenerFunc>(&NoRender::onWeather));
    listen<HideHandEvent>(static_cast<EventListenerFunc>(&NoRender::onHideHand));
    listen<BobMovementEvent>(static_cast<EventListenerFunc>(&NoRender::onBobMovement));
}

void NoRender::onWeather(Event& evG) {
    auto& ev = reinterpret_cast<WeatherEvent&>(evG);
    if (std::get<BoolValue>(noWeather).value) ev.setShowWeather(false);
}

void NoRender::onHideHand(Event& evG) {
    auto& ev = reinterpret_cast<HideHandEvent&>(evG);
    if (std::get<BoolValue>(noHand).value) ev.getValue() = true;
}

void NoRender::onBobMovement(Event& evG) {
    if (std::get<BoolValue>(noViewBob).value) reinterpret_cast<Cancellable&>(evG).setCancelled(true);
}
