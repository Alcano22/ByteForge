#pragma once

#include "Engine/Scripting/NativeScripts.h"

#include <functional>
#include <map>
#include <string>

namespace ByteForge
{
    struct NativeScriptClass
    {
        NativeScripts::Factory Create;
        NativeScripts::Functions Callable;
    };

    using NativeScriptFactories = std::map<std::string, NativeScriptClass, std::less<>>;

    [[nodiscard]] NativeScriptFactories& GetNativeScriptFactories();
}
