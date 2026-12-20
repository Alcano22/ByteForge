#include "Scripting/API/TimeAPI.h"

#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneTime.h"
#include "Engine/Scripting/API/ScriptAPI.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ByteForge
{
    namespace
    {
        const SceneTime& RequireTime(const ScriptCallContext& context) { return context.RequireScene().GetTime(); }

        f32 TimeDeltaTime(const ScriptCallContext& context) { return RequireTime(context).GetDeltaTime(); }

        f32 TimeElapsed(const ScriptCallContext& context)
        {
            return static_cast<f32>(RequireTime(context).GetElapsed());
        }

        i32 TimeFrameCount(const ScriptCallContext& context)
        {
            constexpr u64 Max = static_cast<u64>(std::numeric_limits<i32>::max());
            return static_cast<i32>(std::min(RequireTime(context).GetFrameCount(), Max));
        }

        f32 TimeUnscaledDeltaTime(const ScriptCallContext& context)
        {
            return RequireTime(context).GetUnscaledDeltaTime();
        }

        f32 TimeUnscaledElapsed(const ScriptCallContext& context)
        {
            return static_cast<f32>(RequireTime(context).GetUnscaledElapsed());
        }

        f32 TimeGetTimeScale(const ScriptCallContext& context) { return RequireTime(context).GetTimeScale(); }

        void TimeSetTimeScale(const ScriptCallContext& context, const f32 scale)
        {
            if (!std::isfinite(scale) || scale < 0.0f)
                throw ScriptError("The time scale must be 0 or greater");

            context.RequireScene().GetTime().SetTimeScale(scale);
        }
    }

    void RegisterTimeAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&TimeDeltaTime>("Time.DeltaTime", "Delta Time", Pure);
        api.Register<&TimeElapsed>("Time.Elapsed", "Time Since Start", Pure);
        api.Register<&TimeFrameCount>("Time.FrameCount", "Frame Count", Pure);
        api.Register<&TimeUnscaledDeltaTime>("Time.UnscaledDeltaTime", "Unscaled Delta Time", Pure);
        api.Register<&TimeUnscaledElapsed>("Time.UnscaledElapsed", "Unscaled Time Since Start", Pure);
        api.Register<&TimeGetTimeScale>("Time.GetTimeScale", "Get Time Scale", Pure);
        api.Register<&TimeSetTimeScale>("Time.SetTimeScale", "Set Time Scale", Impure, { "Scale" });
    }
}
