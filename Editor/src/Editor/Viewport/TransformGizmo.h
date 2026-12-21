#pragma once

namespace ByteForge
{
    class Camera;
    class EditorCamera2D;
    class ViewportCanvas;
    struct TransformComponent;

    enum class TransformTool { Move, Rotate, Scale };
    enum class TransformSpace { Global, Local };

    struct GizmoInteraction
    {
        bool Hovered = false;
        bool Active = false;
        bool Changed = false;
    };

    struct SnapSettings
    {
        static constexpr f32 MinStep = 0.0001f;

        f32 Move = 0.5f;
        f32 RotateDegrees = 15.0f;
        f32 Scale = 0.1f;

        bool Always = false;

        [[nodiscard]] f32 For(const TransformTool tool) const
        {
            switch (tool)
            {
                case TransformTool::Move:   return Move;
                case TransformTool::Rotate: return RotateDegrees;
                case TransformTool::Scale:  return Scale;
            }
            return Move;
        }
    };

    namespace TransformGizmo
    {
        void BeginFrame();

        GizmoInteraction Manipulate(TransformComponent& transform, TransformTool tool, TransformSpace space,
                                    const EditorCamera2D& camera, const ViewportCanvas& canvas, f32 snap);

        GizmoInteraction Manipulate3D(TransformComponent& transform, TransformTool tool, TransformSpace space,
                                      const Camera& camera, const ViewportCanvas& canvas, f32 snap);
    }
}
