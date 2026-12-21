#pragma once

#include <Engine/Core/Core.h>

#include <functional>
#include <string>
#include <vector>

namespace ByteForge
{
    class EditorContext;

    class CommandPalette
    {
    public:
        void Open() { m_OpenRequested = true; }
        void Draw(EditorContext& context);

    private:
        struct Entry
        {
            std::string Id;
            std::string Text;
            usize CategoryLength = 0;
            std::string Shortcut;
            bool Enabled = true;
            const char* DisabledReason = nullptr;
            std::function<void(EditorContext&)> Run;
        };

        [[nodiscard]] static std::vector<Entry> CollectEntries(EditorContext& context);
        void UpdateMatches();

        void HandleKeys(EditorContext& context);
        void DrawResults(EditorContext& context);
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
