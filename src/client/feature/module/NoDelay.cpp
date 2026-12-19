#include "pch.h"
#include "NoDelay.h"

NoDelay::NoDelay()
    : Module(
        "NoDelay",
        L"No Delay",
        L"Client-side responsiveness options; does not bypass server cooldowns",
        HUD
    ) {
    addSetting(
        "attackResponse",
        L"Attack Response",
        L"Reserved for supported client-side attack input responsiveness improvements",
        attackResponse
    );

    addSetting(
        "blockInteraction",
        L"Block Interaction",
        L"Reserved for supported client-side block interaction responsiveness improvements",
        blockInteraction
    );

    addSetting(
        "itemSwitching",
        L"Item Switching",
        L"Reserved for supported client-side hotbar switching responsiveness improvements",
        itemSwitching
    );

    addSetting(
        "inputBuffer",
        L"Input Buffer",
        L"Reserved for supported local input buffering improvements",
        inputBuffer
    );

    addSetting(
        "mouseResponse",
        L"Mouse Response",
        L"Reserved for supported local mouse input responsiveness improvements",
        mouseResponse
    );

    addSetting(
        "fpsStability",
        L"FPS Stability",
        L"Reserved for client-side frame-time improvements",
        fpsStability
    );

    addSetting(
        "useItemOptimizer",
        L"Use Item Optimizer",
        L"Reserved for supported local item-use responsiveness improvements",
        useItemOptimizer
    );

    addSetting(
        "anchorGlowstoneOptimizer",
        L"Anchor Glowstone Optimizer",
        L"Reserved for supported local glowstone-in-respawn-anchor interaction improvements",
        anchorGlowstoneOptimizer
    );

    addSetting(
        "crystalPlacementOptimizer",
        L"Crystal Placement Optimizer",
        L"Reserved for supported local crystal placement responsiveness improvements",
        crystalPlacementOptimizer
    );

    addSetting(
        "crystalBreakingOptimizer",
        L"Crystal Breaking Optimizer",
        L"Reserved for supported local crystal breaking responsiveness improvements",
        crystalBreakingOptimizer
    );

    addSetting(
        "entityInteractionOptimizer",
        L"Entity Interaction Optimizer",
        L"Reserved for supported local entity interaction responsiveness improvements",
        entityInteractionOptimizer
    );
}
