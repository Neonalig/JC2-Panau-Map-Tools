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

unsigned maptools::Radar::Paint(const std::vector<Point>& points, Pixels& pixels) const
{
    constexpr float half = side * 0.5f;
    constexpr unsigned colors[] = {0xff3333, 0x10ff40, 0xc030ff, 0x58ffee};
    pixels.fill(0);
    unsigned count = 0;
    for (const auto& point : points)
    {
        const float dx = (point.x - x) / range;
        const float dz = (point.y - z) / range;
        const float reach = std::sqrt(dx * dx + dz * dz);
        if (!(point.opacity > 0) || !(reach < (point.kind == Dot::Faction ? rimLimit : rim)))
            continue;
        const auto opacity = static_cast<unsigned>(std::round(255 * alpha * std::min(point.opacity, 1.0f)));
        const auto fill = Color(colors[static_cast<unsigned>(point.kind)], opacity);
        const auto outline = Color(0x101010, opacity);
        if (reach >= rim)
        {
            // Match the stock objective indicator: an arrow on the rim pointing at the target.
            const float ux = (cosine * dx - sine * dz) / reach;
            const float uy = (sine * dx + cosine * dz) / reach;
            const float ax = half + half * rim * ux;
            const float ay = half + half * rim * uy;
            for (int row = -7; row <= 7; ++row)
                for (int col = -7; col <= 7; ++col)
                {
                    const float px = std::round(ax) + col - ax;
                    const float py = std::round(ay) + row - ay;
                    const float along = px * ux + py * uy;
                    const float across = std::abs(py * ux - px * uy);
                    const float spread = (5.0f - along) * 0.6f;
                    if (along > 6.5f || along < -4.5f || across > spread + 1.5f)
                        continue;
                    const int pxl = static_cast<int>(std::round(ax)) + col;
                    const int pyl = static_cast<int>(std::round(ay)) + row;
                    if (pxl < 0 || pyl < 0 || pxl >= static_cast<int>(side) || pyl >= static_cast<int>(side))
                        continue;
                    pixels[pyl * side + pxl] = along <= 5.0f && along >= -3.0f && across <= spread ? fill : outline;
                }
            ++count;
            continue;
        }
        const int cx = static_cast<int>(std::round(half + half * (cosine * dx - sine * dz)));
        const int cy = static_cast<int>(std::round(half + half * (sine * dx + cosine * dz)));
        for (int row = -4; row <= 4; ++row)
            for (int col = -4; col <= 4; ++col)
            {
                const int distance = row * row + col * col;
                if (distance <= 16)
                    pixels[(cy + row) * side + cx + col] = distance <= 9 ? fill : outline;
            }
        ++count;
    }
    return count;
}
