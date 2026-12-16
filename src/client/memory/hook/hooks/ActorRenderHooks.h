#pragma once
#include "../Hook.h"
#include "util/LMath.h"

namespace SDK {
    class ActorRenderDispatcher;
    class BaseActorRenderContext;
    class Actor;
}

// Hooks ActorRenderDispatcher::render (signature already registered in Addresses.h / Latite.cpp, and its
// prototype is the one SDK::ActorRenderDispatcher::renderUI already calls). Used by the Render Optimizer module.
class ActorRenderHooks : public HookGroup {
    static void __fastcall ActorRenderDispatcher_render(SDK::ActorRenderDispatcher* self,
                                                        SDK::BaseActorRenderContext* ctx, SDK::Actor* actor,
                                                        Vec3 const& a, Vec3 const& b, Vec2 const& rot, bool flag);

public:
    ActorRenderHooks();
};
