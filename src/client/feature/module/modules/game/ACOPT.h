#pragma once
#include "../../Module.h"

// Port of Horion's module (https://github.com/horionclient/horion)
// Original: CC BY-NC 4.0, non-commercial use only, credit Horion.
// For private-world testing only.

class ACOPT : public Module {
public:
    ACOPT();

    void onTick(Event& ev);
    void onEnable() override;
    void onDisable() override;

private:
    // settings (all floats so they work with sliders)
    ValueType breakRange = FloatValue(6.f);    // "Range" (non-enhanced destroy)
    ValueType crystalRange = FloatValue(10.f); // "Crystal range" (enhanced destroy: crystal near a target)
    ValueType placeRange = FloatValue(3.f);    // "Place range" (search radius around target)
    ValueType playerRange = FloatValue(5.f);   // "Player range" (how far a target can be)
    ValueType autoSelect = BoolValue(true);
    ValueType autoPlace = BoolValue(true);
    ValueType enhancePlace = BoolValue(true);   // place around targets (off = place on block you look at)
    ValueType enhanceDestroy = BoolValue(true); // only break crystals near a target

    int phase = 0;
    int prevSlot = -1;
    bool switched = false;
    std::vector<SDK::Actor*> targets;

    void findTargets(SDK::LocalPlayer* lp, SDK::Level* level);
    void placeAround(SDK::LocalPlayer* lp, Vec3 const& around);
    void breakCrystals(SDK::LocalPlayer* lp, SDK::Level* level);
};
