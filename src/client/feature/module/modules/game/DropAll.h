#pragma once

#include "client/feature/module/Module.h"

class DropAll : public Module {
public:
    DropAll();

private:
    void onKey(Event& ev);

    ValueType dropKey = KeyValue(0);
    bool keyWasDown = false;
};
