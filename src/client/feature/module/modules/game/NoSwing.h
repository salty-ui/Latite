#pragma once
#include "../../Module.h"

// NoSwing: your hand stays still instead of swinging when you place blocks, attack or use items.
class NoSwing : public Module {
public:
    NoSwing();
    ~NoSwing() override;
    void onDisable() override;

private:
    void onTick(Event& ev);
};
