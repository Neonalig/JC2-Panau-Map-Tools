#pragma once

#include <array>
#include <cstdint>
#include <filesystem>

namespace maptools
{
/// <summary>Alpha mask of the minimap collectible at its native resolution.</summary>
using RadarSprite = std::array<std::uint8_t, 32 * 32>;

/// <summary>Premultiplied BGRA marker at radar resolution.</summary>
struct RadarBadge
{
    static constexpr int side = 40;
    std::array<std::uint32_t, side * side> pixels{};
};

/// <summary>Loads the collectible mask and HUD icons once on the startup worker.</summary>
bool LoadRadarSprite(const std::filesystem::path& game) noexcept;

/// <summary>Returns the stock mask, or null while unavailable.</summary>
const RadarSprite* RadarMask();

/// <summary>Returns a HUD badge for a stock notification slot, or null for an unsupported target.</summary>
const RadarBadge* RadarIcon(int slot);
}
