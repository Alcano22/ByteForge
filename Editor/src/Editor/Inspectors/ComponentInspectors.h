#pragma once

#include "Editor/EditorIcons.h"

#include <Engine/Scene/Entity.h>

#include <span>

namespace ByteForge
{
    class EditorContext;

    enum class ComponentCategory : u8
    {
        None,
        Rendering,
        Lighting,
        Physics2D,
        Physics3D,
        Audio,
        Animation,
        Effects,
        UI
    };

    [[nodiscard]] constexpr const char* ComponentCategoryName(const ComponentCategory category)
    {
        switch (category)
        {
            case ComponentCategory::Rendering: return "Rendering";
            case ComponentCategory::Lighting:  return "Lighting";
            case ComponentCategory::Physics2D: return "Physics 2D";
            case ComponentCategory::Physics3D: return "Physics 3D";
            case ComponentCategory::Audio:     return "Audio";
            case ComponentCategory::Animation: return "Animation";
            case ComponentCategory::Effects:   return "Effects";
            case ComponentCategory::UI:        return "UI";
            case ComponentCategory::None:      break;
        }
        return "Other";
    }

    struct ComponentInspector
    {
        const char* Name = nullptr;
        EditorIcon Icon = EditorIcon::FileScript;
        ComponentCategory Category = ComponentCategory::None;

        bool Removable = true;

        u32 TypeId = 0;

        bool (*Has)(Entity) = nullptr;
        void (*Add)(Entity) = nullptr;
        void (*Remove)(Entity) = nullptr;
        void (*Reset)(Entity) = nullptr;
        void (*Draw)(Entity, EditorContext&) = nullptr;
    };

    [[nodiscard]] std::span<const ComponentInspector> GetComponentInspectors();

    void ValidateComponentInspectors();
}
