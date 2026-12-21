#pragma once

#include <Engine/Core/Core.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

struct ImDrawList;

namespace ByteForge
{
    class EditorContext;
    class Entity;

    class CommandPalette
    {
    public:
        void Open() { m_OpenRequested = true; }
        void Draw(EditorContext& context);

    private:
        enum class Mode : u8
        {
            Commands,
            Entities,
            Assets
        };

        struct Entry
        {
            std::string Id;
            std::string Text;
            usize CategoryLength = 0;
            std::string Hint;
            bool Enabled = true;
            const char* DisabledReason = nullptr;
            bool Remember = false;
            std::function<void(EditorContext&)> Run;
        };

        [[nodiscard]] static Entry MakeCommand(std::string id, std::string_view category, std::string_view label,
                                               std::string shortcut, bool enabled, const char* disabledReason,
                                               std::function<void(EditorContext&)> run);

        [[nodiscard]] static std::vector<Entry> CollectCommands(EditorContext& context);
        [[nodiscard]] static std::vector<Entry> CollectEntities(const EditorContext& context);
        [[nodiscard]] static std::vector<Entry> CollectAssets(const EditorContext& context);
        static void AddEntityTree(Entity entity, const std::string& parentPath, std::vector<Entry>& entries);

        [[nodiscard]] static Mode ModeOf(std::string_view query);
        [[nodiscard]] std::string_view GetPattern() const;

        void UpdateMatches(EditorContext& context);

        void HandleKeys(EditorContext& context);
        void DrawResults(EditorContext& context);
        void DrawRow(usize row, ImDrawList* drawList, bool mouseMoved, std::optional<usize>& clicked);
        void Execute(usize matchIndex, EditorContext& context);

        void LoadRecent();
        void RememberRecent(const std::string& id);

    private:
        struct Match
        {
            usize Index = 0;
            std::vector<usize> Positions;
            i32 Score = 0;
        };

        Mode m_Mode = Mode::Commands;
        bool m_HasEntries = false;
        std::vector<Entry> m_Entries;
        std::vector<Match> m_Matches;

        std::string m_Query;
        usize m_Highlighted = 0;
        usize m_RecentRows = 0;

        std::vector<std::string> m_Recent;
        bool m_RecentLoaded = false;

        bool m_OpenRequested = false;
        bool m_FocusInput = false;
        bool m_ScrollToHighlight = false;
    };
}
