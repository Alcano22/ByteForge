#include "Editor/EditorState.h"
#include "Editor/EditorPaths.h"

#include <Engine/Core/FileSystem.h>
#include <Engine/Core/Log.h>

#include <system_error>
#include <utility>

namespace ByteForge::EditorState
{
    namespace
    {
        fs::path GetFile() { return GetStateDirectory() / "EditorState.json"; }
    }

    nlohmann::json Read()
    {
        Result<nlohmann::json> state = ReadJsonFile(GetFile());
        return state && state->is_object() ? std::move(*state) : nlohmann::json::object();
    }

    void Update(const std::function<void(nlohmann::json&)>& change)
    {
        nlohmann::json state = Read();
        change(state);

        const fs::path file = GetFile();

        std::error_code error;
        fs::create_directories(file.parent_path(), error);

        if (const auto written = WriteJsonFile(file, state); !written)
            APP_ERROR("Cannot save the editor state: {}", written.error());
    }
}
