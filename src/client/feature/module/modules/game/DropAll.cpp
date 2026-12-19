#include "pch.h"
#include "DropAll.h"

#include <Windows.h>

#include "client/event/events/KeyUpdateEvent.h"

namespace {
    void sendDropAll() {
        INPUT inputs[4] = {};

        // Ctrl down
        inputs[0].type = INPUT_KEYBOARD;
        inputs[0].ki.wVk = VK_CONTROL;

        // Q down
        inputs[1].type = INPUT_KEYBOARD;
        inputs[1].ki.wVk = 'Q';

        // Q up
        inputs[2].type = INPUT_KEYBOARD;
        inputs[2].ki.wVk = 'Q';
        inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;

        // Ctrl up
        inputs[3].type = INPUT_KEYBOARD;
        inputs[3].ki.wVk = VK_CONTROL;
        inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;

        SendInput(4, inputs, sizeof(INPUT));
    }
}

DropAll::DropAll()
    : Module(
        "DropAll",
        L"Drop All",
        L"Drop the entire selected item stack with one key",
        GAME
    ) {
    addSetting(
        "dropKey",
        L"Drop All Key",
        L"Key used to drop the entire selected stack",
        dropKey
    );

    listen<KeyUpdateEvent>(
        static_cast<EventListenerFunc>(&DropAll::onKey)
    );
}

void DropAll::onKey(Event& evGeneric) {
    auto& ev = reinterpret_cast<KeyUpdateEvent&>(evGeneric);

    const int configuredKey = std::get<KeyValue>(dropKey).value;

    if (configuredKey == 0 || ev.getKey() != configuredKey)
        return;

    if (!ev.isDown()) {
        keyWasDown = false;
        return;
    }

    if (keyWasDown)
        return;

    keyWasDown = true;

    if (ev.inUI())
        return;

    sendDropAll();
}
