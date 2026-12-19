#pragma once

#include "Engine/Core/Core.h"

namespace ByteForge
{
    class Scene;
    struct AnimatorComponent;

    class AnimationSystem
    {
    public:
        static void Restart(AnimatorComponent& animator);

        static void Update(Scene& scene, f32 deltaTime);
    };
}
