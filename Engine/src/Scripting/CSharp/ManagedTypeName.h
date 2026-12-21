#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scripting/ScriptBackend.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace ByteForge
{
    [[nodiscard]] inline ScriptTitle ManagedTitle(const std::string_view fullName)
    {
        const usize typeStart = fullName.rfind('.', fullName.find('+'));

        ScriptTitle title;
        if (typeStart == std::string_view::npos)
            title.Name = fullName;
        else
        {
            title.Name = fullName.substr(typeStart + 1);
            title.Qualifier = fullName.substr(0, typeStart);
        }

        std::ranges::replace(title.Name, '+', '.');
        return title;
    }

    [[nodiscard]] inline std::string ManagedMenuPath(const std::string_view fullName)
    {
        ScriptTitle title = ManagedTitle(fullName);
        if (title.Qualifier.empty())
            return title.Name;

        std::ranges::replace(title.Qualifier, '.', '/');
        return title.Qualifier + '/' + title.Name;
    }
}
