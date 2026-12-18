#pragma once

#include <cstdint>
#include <vector>
#include <filesystem>

namespace maptools
{
enum class Dot { Destructible, Resource, SAM, Faction };

struct Point
{
    float x, y;
    Dot kind;
    float opacity;
    float centerX, centerY;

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
    const Point* Closest(float x, float y, float radius) const;
    float Opacity(float iconX, float iconY);
};

struct MapClock
{
    std::int64_t last{};

    float Step(std::int64_t now, std::int64_t frequency);
};

std::vector<Point> Remaining(unsigned& liveCompleted) noexcept;
void ConfigureCompletion(const std::filesystem::path& config);
}
