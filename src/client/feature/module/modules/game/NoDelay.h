#pragma once

#include "client/feature/module/Module.h"

// NoDelay exposes client-side responsiveness options.
// It intentionally does not alter server cooldowns, packet timing, or automate
// crystal placement/breaking.
class NoDelay : public Module {
public:
    NoDelay();

private:
    ValueType attackResponse = BoolValue(false);
    ValueType blockInteraction = BoolValue(false);
    ValueType itemSwitching = BoolValue(false);
    ValueType inputBuffer = BoolValue(false);
    ValueType mouseResponse = BoolValue(false);
    ValueType fpsStability = BoolValue(false);

    ValueType useItemOptimizer = BoolValue(false);
    ValueType anchorGlowstoneOptimizer = BoolValue(false);

    ValueType crystalPlacementOptimizer = BoolValue(false);
    ValueType crystalBreakingOptimizer = BoolValue(false);
    ValueType entityInteractionOptimizer = BoolValue(false);
};
