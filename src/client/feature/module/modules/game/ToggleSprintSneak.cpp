
#include "pch.h"
#include "ToggleSprintSneak.h"
#include "client/event/events/TickEvent.h"
#include "client/event/events/BeforeMoveEvent.h"
#include "client/event/events/AfterMoveEvent.h"
#include "mc/common/client/input/ClientInputHandler.h"

ToggleSprintSneak::ToggleSprintSneak()
    : TextModule("ToggleSprintSneak", LocalizeString::get("client.textmodule.toggleSprintSneak.name"),
                 LocalizeString::get("client.textmodule.toggleSprintSneak.desc"), GAMEHUD, 400.f, 0, true) {
    listen<TickEvent>(static_cast<EventListenerFunc>(&ToggleSprintSneak::onTick));
    listen<BeforeMoveEvent>(static_cast<EventListenerFunc>(&ToggleSprintSneak::beforeMove));
    listen<AfterMoveEvent>(static_cast<EventListenerFunc>(&ToggleSprintSneak::afterMove));
    listen<KeyUpdateEvent>(static_cast<EventListenerFunc>(&ToggleSprintSneak::onKey));

    addSetting("label", LocalizeString::get("client.textmodule.toggleSprintSneak.label.name"),
               LocalizeString::get("client.textmodule.toggleSprintSneak.label.desc"), label);

    addSetting("toggleSprint", LocalizeString::get("client.textmodule.toggleSprintSneak.toggleSprint.name"),
               LocalizeString::get("client.textmodule.toggleSprintSneak.toggleSprint.desc"), sprint);

    addSetting("alwaysSprint", LocalizeString::get("client.textmodule.toggleSprintSneak.alwaysSprint.name"),
               LocalizeString::get("client.textmodule.toggleSprintSneak.alwaysSprint.desc"), alwaysSprint,
               "toggleSprint"_istrue);

    addSetting("toggleSneak", LocalizeString::get("client.textmodule.toggleSprintSneak.toggleSneak.name"),
               LocalizeString::get("client.textmodule.toggleSprintSneak.toggleSneak.desc"), sneak);
}

void ToggleSprintSneak::onTick(Event& evGeneric) {
    auto& ev = reinterpret_cast<TickEvent&>(evGeneric);

    auto client = SDK::ClientInstance::get();
    if (!client) return;

    auto plr = client->getLocalPlayer();
    if (!plr) return;

    auto input = plr->getMoveInputComponent();
    if (!input) return;

    const bool sprintEnabled = std::get<BoolValue>(sprint);
    const bool alwaysEnabled = sprintEnabled && std::get<BoolValue>(alwaysSprint);

    // Always Sprint takes priority over manual key toggles.
    if (alwaysEnabled) {
        toggleSprinting = true;
    }

    if (std::get<BoolValue>(sneak) && toggleSneaking) {
        left = L"Sneaking";
        right = L"Toggled";
    }
    else if ((sprintEnabled && toggleSprinting) || realSprint) {
        left = L"Sprinting";
        input->rawInputState.sprintDown = true;

        if (alwaysEnabled) {
            right = L"Always";
        }
        else if (toggleSprinting) {
            right = L"Toggled";
        }
        else if (realSprint) {
            right = L"Key Held";
        }
    }
    else {
        left = L"Sprinting";
        right = L"Off";
    }

    // Do not let the physical sprint key disable Always Sprint.
    if (realSprint && !lastSprintKey && !alwaysEnabled) {
        toggleSprinting = !toggleSprinting;
    }

    if (realSneaking && !lastSneakKey) {
        toggleSneaking = !toggleSneaking;
    }

    // Reassert Always Sprint after processing key presses.
    if (alwaysEnabled) {
        toggleSprinting = true;
        input->rawInputState.sprintDown = true;
    }

    lastSprintKey = realSprint;
    lastSneakKey = realSneaking;
}

void ToggleSprintSneak::beforeMove(Event& evGeneric) {
    auto& ev = reinterpret_cast<BeforeMoveEvent&>(evGeneric);
}

void ToggleSprintSneak::afterMove(Event& evGeneric) {
    auto& ev = reinterpret_cast<AfterMoveEvent&>(evGeneric);

    auto moveInput = ev.getMoveInputHandler();
    if (!moveInput) return;

    realSneaking = moveInput->rawInputState.sneakDown;

    const bool sprintEnabled = std::get<BoolValue>(sprint);
    const bool alwaysEnabled = sprintEnabled && std::get<BoolValue>(alwaysSprint);

    if (alwaysEnabled || (sprintEnabled && toggleSprinting)) {
        moveInput->rawInputState.sprintDown = true;
    }

    if (std::get<BoolValue>(sneak) && toggleSneaking) {
        moveInput->rawInputState.sneakDown = true;
    }
}

void ToggleSprintSneak::onKey(Event& evGeneric) {
    auto& ev = reinterpret_cast<KeyUpdateEvent&>(evGeneric);

    auto client = SDK::ClientInstance::get();
    if (!client || !client->inputHandler ||
        !client->inputHandler->mappingFactory ||
        !client->inputHandler->mappingFactory->defaultKeyboardLayout) {
        return;
    }

    if (ev.getKey() ==
        client->inputHandler->mappingFactory->defaultKeyboardLayout->findValue("sprint")) {
        realSprint = ev.isDown();
    }
}

std::wstringstream ToggleSprintSneak::text(bool isDefault, bool inEditor) {
    std::wstringstream wss;
    wss << left << " (" << right << ")";
    return wss;
}

bool ToggleSprintSneak::isActive() {
    return std::get<BoolValue>(this->label);
}
