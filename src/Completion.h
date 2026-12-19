#pragma once

#include <cstdint>
#include <filesystem>
#include <unordered_set>
#include <vector>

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

/// <summary>Remaining targets read from the save and the live map icons.</summary>
/// <remarks>Points use catalog coordinates: world X and Z plus 16384.</remarks>
struct Targets
{
    std::vector<Point> points;
    /// <summary>Every uncollected faction item, whatever the FactionItems setting.</summary>
    std::vector<Point> factionItems;
    /// <summary>IconKey of each faction item icon that has a visible dot.</summary>
    std::unordered_set<std::uint64_t> shownFactionIcons;
    unsigned liveCompleted{};
    bool valid{};
};

/// <summary>Identifies a map icon by its raw world X and Z.</summary>
std::uint64_t IconKey(float x, float z);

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

Targets Remaining() noexcept;
/// <summary>Reads the FogOfWar setting.</summary>
/// <remarks>Startup only. The PDA bundle bakes in the matching zoom limits.</remarks>
void ConfigureFog(const std::filesystem::path& config);
/// <summary>Reads the FactionItems and ShowSAMs settings.</summary>
/// <returns>True when either changed.</returns>
/// <remarks>Call from the thread that calls Remaining.</remarks>
bool ConfigureFilters(const std::filesystem::path& config);
}
