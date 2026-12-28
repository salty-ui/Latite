#pragma once
#include "../../Module.h"

// Skips drawing players/entities that are far from your chunk. They still exist and tick; only rendering is skipped.
class EntityCulling : public Module {
public:
    EntityCulling();

private:
    void onRenderEntity(Event& ev);

    ValueType cullPlayers = BoolValue(true);
    ValueType cullEntities = BoolValue(true);
    ValueType chunkRadius = IntValue(0); // 0 = only your own chunk
};
