#pragma once

#include "Completion.h"
#include "JC2Canvas.h"
#include <array>

namespace maptools
{
struct Radar
{
    static constexpr unsigned side = 256;
    /// <summary>Dot reach as a fraction of the radar radius.</summary>
    static constexpr float rim = 0.93f;
    /// <summary>Faction items up to this many radar radii away show as an arrow on the rim.</summary>
    static constexpr float rimLimit = 4.0f;
    using Pixels = std::array<std::uint32_t, side * side>;

    float left{}, top{}, width{}, height{}, alpha{};
    float x{}, z{}, sine{}, cosine{}, range{};

    bool Read(const BYTE* minimap);
    bool Place(unsigned screenWidth, unsigned screenHeight, jc2::Placement& rect) const;
    unsigned Paint(const std::vector<Point>& points, Pixels& pixels) const;
};
}
