#include "Engine/Renderer/ShadowAtlas.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace ByteForge
{
    namespace
    {
        u32 CompactBits(u32 x)
        {
            x &= 0x55555555u;
            x = (x | (x >> 1)) & 0x33333333u;
            x = (x | (x >> 2)) & 0x0F0F0F0Fu;
            x = (x | (x >> 4)) & 0x00FF00FFu;
            x = (x | (x >> 8)) & 0x0000FFFFu;
            return x;
        }

        glm::uvec2 MortonToCell(const u32 index) { return { CompactBits(index), CompactBits(index >> 1) }; }
    }

    std::vector<std::vector<ShadowAtlasTile> > LayoutShadowAtlas(const std::span<const ShadowAtlasRequest> requests,
                                                                 const u32 atlasSize, const u32 minTileSize,
                                                                 const u32 maxTiles)
    {
        std::vector<std::vector<ShadowAtlasTile>> layout(requests.size());
        if (requests.empty() || minTileSize == 0 || atlasSize < minTileSize)
            return layout;

        const u64 cellsPerSide = atlasSize / minTileSize;
        const u64 capacity = cellsPerSide * cellsPerSide;

        std::vector<u32> sizes(requests.size(), 0);
        u32 tiles = 0;
        for (usize i = 0; i < requests.size(); ++i)
        {
            const ShadowAtlasRequest& request = requests[i];
            if (request.Faces == 0 || tiles + request.Faces > maxTiles) continue;

            const u32 largest = std::bit_floor(std::clamp(request.MaxSize, minTileSize, atlasSize));
            const f32 importance = std::isfinite(request.Importance) ? std::clamp(request.Importance, 0.0f, 1.0f)
                                                                     : 0.0f;
            const auto wished = static_cast<u32>(static_cast<f32>(largest) * importance);

            sizes[i] = std::clamp(std::bit_floor(std::max(wished, 1u)), minTileSize, largest);
            tiles += request.Faces;
        }

        const auto area = [&](const usize i) -> u64
        {
            const u64 cells = sizes[i] / minTileSize;
            return cells * cells * requests[i].Faces;
        };

        u64 used = 0;
        for (usize i = 0; i < requests.size(); ++i)
            used += area(i);

        while (used > capacity)
        {
            usize victim = requests.size();
            for (usize i = requests.size(); i-- > 0;)
            {
                if (sizes[i] > minTileSize)
                {
                    victim = i;
                    break;
                }
            }

            if (victim < requests.size())
            {
                used -= area(victim);
                sizes[victim] /= 2;
                used += area(victim);
                continue;
            }

            for (usize i = requests.size(); i-- > 0;)
            {
                if (sizes[i] > 0)
                {
                    used -= area(i);
                    sizes[i] = 0;
                    break;
                }
            }
        }

        struct Pending
        {
            usize Request = 0;
            u32 Size = 0;
        };

        std::vector<Pending> pending;
        for (usize i = 0; i < requests.size(); ++i)
        {
            if (sizes[i] == 0) continue;
            for (u32 face = 0; face < requests[i].Faces; ++face)
                pending.push_back({ i, sizes[i] });
        }
        std::ranges::stable_sort(pending, std::ranges::greater{}, &Pending::Size);

        u32 cursor = 0;
        for (const Pending& tile : pending)
        {
            layout[tile.Request].push_back({ .Offset = MortonToCell(cursor) * minTileSize, .Size = tile.Size });
            const u32 cells = tile.Size / minTileSize;
            cursor += cells * cells;
        }
        return layout;
    }
}
