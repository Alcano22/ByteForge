#include "Editor/EditorClipboard.h"

#include <Engine/Core/Core.h>

#include <imgui.h>

#include <string_view>
#include <utility>

namespace ByteForge::EditorClipboard
{
    namespace
    {
        constexpr std::string_view EntitiesFormat  = "byteforge.entities";
        constexpr std::string_view ComponentFormat = "byteforge.component";

        constexpr i32 Version = 1;

        void Write(const std::string_view format, nlohmann::json data)
        {
            const nlohmann::json clip{
                { "format",  std::string(format) },
                { "version", Version             },
                { "data",    std::move(data)     }
            };
            ImGui::SetClipboardText(clip.dump().c_str());
        }

        std::optional<nlohmann::json> Read(const std::string_view format)
        {
            const char* text = ImGui::GetClipboardText();
            if (text == nullptr || text[0] != '{')
                return std::nullopt;

            nlohmann::json clip = nlohmann::json::parse(text, nullptr, false);
            if (clip.is_discarded() || !clip.is_object())
                return std::nullopt;

            if (clip.value("format", std::string{}) != format || clip.value("version", 0) != Version)
                return std::nullopt;

            const auto data = clip.find("data");
            if (data == clip.end())
                return std::nullopt;

            return std::move(*data);
        }
    }

    void SetEntities(nlohmann::json subtrees) { Write(EntitiesFormat, std::move(subtrees)); }

    std::optional<nlohmann::json> GetEntities()
    {
        std::optional<nlohmann::json> data = Read(EntitiesFormat);
        if (!data || !data->is_array())
            return std::nullopt;
        return data;
    }

    void SetComponent(const ComponentValues& values)
    {
        Write(ComponentFormat, { { "key", values.Key }, { "values", values.Data } });
    }

    std::optional<ComponentValues> GetComponent()
    {
        std::optional<nlohmann::json> data = Read(ComponentFormat);
        if (!data || !data->is_object())
            return std::nullopt;

        const auto key = data->find("key");
        const auto values = data->find("values");
        if (key == data->end() || !key->is_string() || values == data->end())
            return std::nullopt;

        return ComponentValues{ .Key = key->get<std::string>(), .Data = std::move(*values) };
    }
}
