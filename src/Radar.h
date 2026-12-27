#pragma once

#include "Completion.h"
#include "RadarSprite.h"
#include "JC2Canvas.h"
#include <array>

namespace maptools
{
struct Radar
{
    static constexpr unsigned side = 256;
    using Pixels = std::array<std::uint32_t, side * side>;

    float left{}, top{}, width{}, height{}, alpha{};
    float x{}, z{}, sine{}, cosine{}, range{};

    bool Read(const BYTE* minimap);
    bool Place(unsigned screenWidth, unsigned screenHeight, jc2::Placement& rect) const;
    unsigned Paint(const std::vector<Point>& points, Pixels& pixels, MarkerStyle style = MarkerStyle::Adaptive) const;
};
}
