#pragma once

#include <Engine/Math/ColorGradient.h>
#include <Engine/Math/FloatCurve.h>

namespace ByteForge::EditorUI
{
    struct KeyframeEdit
    {
        bool Changed = false;
        bool Committed = false;
    };

    KeyframeEdit GradientField(const char* label, ColorGradient& gradient);

    KeyframeEdit CurveField(const char* label, FloatCurve& curve);
}
