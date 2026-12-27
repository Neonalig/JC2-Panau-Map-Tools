#include "Radar.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
std::uint32_t Color(std::uint32_t rgb, unsigned alpha)
{
    const auto channel = [alpha](unsigned value) { return (value & 255) * alpha / 255; };
    return alpha << 24 | channel(rgb >> 16) << 16 | channel(rgb >> 8) << 8 | channel(rgb);
}
}

bool maptools::Radar::Read(const BYTE* minimap)
{
    // The minimap's root widget stores normalized screen bounds and inherits parent visibility.
    const BYTE* widget = minimap + 0x3c;
    for (int depth = 0; widget; ++depth)
    {
        if (depth >= 16 || !(widget[0x5c] & 2))
            return false;
        std::memcpy(&widget, widget + 0x34, sizeof(widget));
    }
    alpha = minimap[0x94] / 255.0f;
    if (!alpha)
        return false;
    const auto field = [minimap](unsigned offset) {
        float value;
        std::memcpy(&value, minimap + offset, sizeof(value));
        return value;
    };
    left = field(0x50);
    top = field(0x54);
    width = field(0x60);
    height = field(0x64);
    const float radius = field(0xd4);
    const float scale = field(0xd8);
    const float extent = field(0xe4);
    if (!(left >= 0 && top >= 0 && width > 0 && height > 0 && left + width <= 1 && top + height <= 1 &&
        radius > 0 && scale > 0 && extent > 0))
        return false;
    // Match the stock icon transform using the active map origin and the camera's horizontal axis.
    x = field(0x128) + 16384;
    z = field(0x130) + 16384;
    range = radius * extent / scale;
    const float axisX = field(0x158);
    const float axisZ = field(0x160);
    const float length = std::hypot(axisX, axisZ);
    if (!(length > 0.0001f && length < 2 && range > 1 && range <= 32768 &&
        std::isfinite(x) && std::isfinite(z)))
        return false;
    sine = axisX / length;
    cosine = axisZ / length;
    return true;
}

bool maptools::Radar::Place(unsigned screenWidth, unsigned screenHeight, jc2::Placement& rect) const
{
    if (!screenWidth || !screenHeight || screenWidth > 32768 || screenHeight > 32768)
        return false;
    const auto w = static_cast<float>(screenWidth);
    const auto h = static_cast<float>(screenHeight);
    rect = {static_cast<int>(std::round(left * w)), static_cast<int>(std::round(top * h)),
        static_cast<unsigned>(std::round(width * w)), static_cast<unsigned>(std::round(height * h))};
    return rect.width && rect.height && rect.x + rect.width <= screenWidth && rect.y + rect.height <= screenHeight;
}

namespace
{
using namespace maptools;

float Fade(float low, float high, float value)
{
    const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

std::uint32_t Mix(std::uint32_t from, std::uint32_t to, unsigned weight)
{
    unsigned result = 0;
    for (unsigned shift = 0; shift < 32; shift += 8)
    {
        const auto a = (from >> shift) & 255, b = (to >> shift) & 255;
        result |= ((a * (255 - weight) + b * weight) / 255) << shift;
    }
    return result;
}

RadarBadge Glass(unsigned tint, const RadarSprite* mask)
{
    RadarBadge result;
    for (int y = -8; y <= 8; ++y)
        for (int x = -8; x <= 8; ++x)
        {
            const auto radius = std::hypot(static_cast<float>(x), static_cast<float>(y));
            const auto glow = mask ? (*mask)[(15 + y) * 32 + 15 + x] : 0;
            unsigned rgb = tint;
            unsigned alpha = 255;
            if (radius > 4.3f)
            {
                rgb = 0x08101a;
                alpha = std::max<unsigned>(glow, static_cast<unsigned>(240 * (1 - Fade(4.8f, 6.1f, radius))));
            }
            else if (radius > 3.5f)
                rgb = Mix(tint, 0xffffff, 135);
            else if (y < 0)
            {
                const float glint = std::hypot(x + 1.3f, y + 1.9f);
                rgb = Mix(tint, 0xffffff, static_cast<unsigned>(30 + 195 * (1 - Fade(0, 2, glint))));
            }
            else if (y > 0)
                rgb = y == 3 ? Mix(tint, 0xffffff, 65) : Mix(tint, 0x040820, 35 * y);
            result.pixels[(y + RadarBadge::side / 2) * RadarBadge::side + x + RadarBadge::side / 2] = Color(rgb, alpha);
        }
    return result;
}

const RadarBadge& DotImage(Dot kind)
{
    constexpr unsigned colors[] = {0xff3333, 0x10ff40, 0xc030ff, 0x58ffee, 0xffc800, 0x3080ff};
    const auto make = [&](const RadarSprite* sprite) {
        std::array<RadarBadge, std::size(colors)> dots{};
        for (unsigned i = 0; i < dots.size(); ++i)
            dots[i] = Glass(colors[i], sprite);
        return dots;
    };
    const auto mask = RadarMask();
    static const auto fallback = make(nullptr);
    if (!mask)
        return fallback[static_cast<unsigned>(kind)];
    static const auto stock = make(mask);
    return stock[static_cast<unsigned>(kind)];
}

struct Marker
{
    const Point* point;
    float x, y, distance;

    bool Native() const { return point->kind == Dot::Objective || point->kind == Dot::Faction; }
};

void Draw(const Marker& marker, const RadarBadge* icon, float blend, float opacity, Radar::Pixels& pixels)
{
    const auto& dot = DotImage(marker.point->kind);
    const int left = static_cast<int>(std::round(marker.x)) - RadarBadge::side / 2;
    const int top = static_cast<int>(std::round(marker.y)) - RadarBadge::side / 2;
    const unsigned weight = static_cast<unsigned>(std::round(255 * blend));
    const unsigned visibility = static_cast<unsigned>(std::round(255 * opacity));
    for (int row = 0; row < RadarBadge::side; ++row)
        for (int col = 0; col < RadarBadge::side; ++col)
        {
            const int index = row * RadarBadge::side + col;
            auto color = dot.pixels[index];
            if (icon && weight)
                color = weight == 255 ? icon->pixels[index] : Mix(color, icon->pixels[index], weight);
            if (!color || static_cast<unsigned>(top + row) >= Radar::side ||
                static_cast<unsigned>(left + col) >= Radar::side)
                continue;
            if (visibility != 255)
                color = Mix(0, color, visibility);
            auto& dest = pixels[(top + row) * Radar::side + left + col];
            if ((color >> 24) >= (dest >> 24))
                dest = color;
        }
}
}

unsigned maptools::Radar::Paint(const std::vector<Point>& points, Pixels& pixels, MarkerStyle style) const
{
    constexpr float half = side * 0.5f;
    pixels.fill(0);
    std::vector<Marker> nearby;
    bool native = false;
    for (const auto& point : points)
    {
        const float dx = (point.x - x) / range;
        const float dz = (point.y - z) / range;
        const float squared = dx * dx + dz * dz;
        if (squared < 0.93f * 0.93f && point.opacity > 0)
        {
            nearby.push_back({&point, half + half * (cosine * dx - sine * dz),
                              half + half * (sine * dx + cosine * dz), half * std::sqrt(squared)});
            native |= nearby.back().Native();
        }
    }

    unsigned count = 0;
    for (const auto& marker : nearby)
    {
        const auto& point = *marker.point;
        if (marker.Native())
            continue;
        const auto* icon = style == MarkerStyle::Dots ? nullptr : RadarIcon(point.slot);
        float blend = icon ? Fade(18, 32, marker.distance) * (1 - Fade(92, 107, marker.distance)) : 0;
        float opacity = std::min(point.opacity, 1.0f) * alpha * Fade(5, 15, marker.distance) *
                        (1 - Fade(110, 119, marker.distance));
        const bool adaptive = blend > 0 && style == MarkerStyle::Adaptive;
        if (native || adaptive)
        {
            // Leave the stock faction and objective icons unobscured in every mode.
            float separation = RadarBadge::side * RadarBadge::side, clearance = separation;
            for (const auto& other : nearby)
            {
                if (&other == &marker)
                    continue;
                const float dx = other.x - marker.x, dy = other.y - marker.y;
                const float squared = dx * dx + dy * dy;
                if (other.Native())
                    clearance = std::min(clearance, squared);
                else if (adaptive)
                    separation = std::min(separation, squared);
            }
            opacity *= Fade(4, 12, std::sqrt(clearance));
            blend *= Fade(20, RadarBadge::side, std::sqrt(std::min(separation, clearance)));
        }
        if (!(opacity > 0))
            continue;
        Draw(marker, icon, blend, opacity, pixels);
        ++count;
    }
    return count;
}
