#pragma once

#include "Engine/Event/Event.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <utility>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API WindowCloseEvent : public Event
    {
    public:
        WindowCloseEvent() = default;

        EVENT_CLASS_TYPE(WindowClose)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    };

    class BYTEFORGE_API WindowResizedEvent : public Event
    {
    public:
        WindowResizedEvent(const u32 width, const u32 height)
            : m_Width(width), m_Height(height) {}

        [[nodiscard]] u32 GetWidth() const { return m_Width; }
        [[nodiscard]] u32 GetHeight() const { return m_Height; }

        [[nodiscard]] std::string ToString() const override
        {
            return std::format("WindowResizedEvent: {}x{}", m_Width, m_Height);
        }

        EVENT_CLASS_TYPE(WindowResized)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)

    private:
        u32 m_Width, m_Height;
    };

    class BYTEFORGE_API FramebufferResizedEvent : public Event
    {
    public:
        FramebufferResizedEvent(const u32 width, const u32 height)
            : m_Width(width), m_Height(height) {}

        [[nodiscard]] u32 GetWidth() const { return m_Width; }
        [[nodiscard]] u32 GetHeight() const { return m_Height; }

        [[nodiscard]] std::string ToString() const override
        {
            return std::format("FramebufferResizedEvent: {}x{}", m_Width, m_Height);
        }

        EVENT_CLASS_TYPE(FramebufferResized)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)

    private:
        u32 m_Width, m_Height;
    };

    class BYTEFORGE_API FileDragMovedEvent : public Event
    {
    public:
        FileDragMovedEvent(const f32 x, const f32 y)
            : m_X(x), m_Y(y) {}

        [[nodiscard]] f32 GetX() const { return m_X; }
        [[nodiscard]] f32 GetY() const { return m_Y; }

        EVENT_CLASS_TYPE(FileDragMoved)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)

    private:
        f32 m_X, m_Y;
    };

    class BYTEFORGE_API FileDragEndedEvent : public Event
    {
    public:
        FileDragEndedEvent() = default;

        EVENT_CLASS_TYPE(FileDragEnded)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    };

    class BYTEFORGE_API FilesDroppedEvent : public Event
    {
    public:
        FilesDroppedEvent(std::vector<fs::path> paths, const f32 x, const f32 y)
            : m_Paths(std::move(paths)), m_X(x), m_Y(y) {}

        [[nodiscard]] const std::vector<fs::path>& GetPaths() const { return m_Paths; }
        [[nodiscard]] f32 GetX() const { return m_X; }
        [[nodiscard]] f32 GetY() const { return m_Y; }

        [[nodiscard]] std::string ToString() const override
        {
            return std::format("FilesDroppedEvent: {} file(s) at {}, {}", m_Paths.size(), m_X, m_Y);
        }

        EVENT_CLASS_TYPE(FilesDropped)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)

    private:
        std::vector<fs::path> m_Paths;
        f32 m_X, m_Y;
    };
}
