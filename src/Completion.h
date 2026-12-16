#pragma once

#include <cstdint>
#include <vector>

namespace maptools
{
struct Point
{
    float x, y;
    bool resource;
    float opacity;
    float centerX, centerY;
    bool sam{};

    void Center();
};

struct VisibleMarkers
{
    static constexpr float tolerance = 32.0f;
    struct Comparison
    {
        float distanceSquared = -1;
        float iconX{}, iconY{}, centerX{}, centerY{};
    };

    std::vector<Point> points;
    Comparison nearest;

    void Select(const std::vector<Point>& candidates, float x, float y, float z, float aspect);
    float Opacity(float iconX, float iconY);
};

struct MapClock
{
    std::int64_t last{};

    float Step(std::int64_t now, std::int64_t frequency);
};

std::vector<Point> Remaining(unsigned& liveCompleted) noexcept;
}
