#pragma once
#include "../../Module.h"

// Hides entities / other players / dropped items by cancelling their render call.
// Particles and block animations are handled by the NoParticlesNoAnimations.mcpack resource pack.
class ParticleAnimationDisabler : public Module {
public:
    ParticleAnimationDisabler();

    void onRenderEntity(Event& ev);

private:
    ValueType hideEntities = BoolValue(false); // mobs and every other non-player, non-item entity
    ValueType hidePlayers = BoolValue(false);  // other players (never yourself)
    ValueType hideItems = BoolValue(false);    // dropped items on the ground
};
