#pragma once

#include <cstdint>
#include <filesystem>
#include <unordered_set>
#include <vector>

namespace maptools
{
enum class Dot { Destructible, Resource, SAM, Faction, Objective, Limbo };

enum class MarkerStyle { Dots, Icons, Adaptive };

struct Point
{
    float x, y;
    Dot kind;
    float opacity;
    float centerX, centerY;
    /// <summary>True when the point counts toward its settlement icon fade at centerX and centerY.</summary>
    bool settlementTarget = true;

    bool allZooms = false;
    int slot = -1;
    float bubble = 0;

    float DrawOpacity(float zoom) const;
    void Center();
};

/// <summary>Map icons of one type and flag combination.</summary>
struct IconGroup
{
    std::uint16_t type;
    std::uint32_t iconFlags, infoFlags;
    unsigned count;

    bool operator==(const IconGroup&) const = default;
};

/// <summary>A faction item and the settlement whose progress decides its visibility.</summary>
struct FactionOwner
{
    float x, y;
    std::uint32_t settlement;
    unsigned done, total;
    bool discovered, completed, shown;
};

/// <summary>A settlement's progress as the PDA shows it.</summary>
struct SettlementStatus
{
    std::uint32_t id;
    /// <summary>Required targets done and in total, from the settlement icon.</summary>
    unsigned done, total;
    /// <summary>True when the PDA draws the completed checkmark.</summary>
    bool discovered, completed;

    bool operator==(const SettlementStatus&) const = default;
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
    /// <summary>Present map icons hidden from the PDA, grouped by type and flags.</summary>
    std::vector<IconGroup> radarOnlyIcons;
    /// <summary>Every settlement map icon.</summary>
    std::vector<SettlementStatus> settlements;
    /// <summary>Owner settlement of each entry in factionItems, in the same order.</summary>
    std::vector<FactionOwner> factionOwners;
    /// <summary>Uncollected pickups outside every settlement, whatever the OutsideItems setting.</summary>
    unsigned outsideRemaining{};
    /// <summary>Remaining destructibles and SAM sites outside every settlement, whatever the OutsideTargets setting.</summary>
    unsigned outsideTargets{};
    /// <summary>Remaining Bridge Limbos, whatever the BridgeLimbos setting.</summary>
    unsigned limbosRemaining{};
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

    /// <summary>PDA dot height. Dots sit between the camera and the ground the cursor hits.</summary>
    static constexpr float depth = -54.0f;
    /// <summary>Lowest drawn opacity a dot can be selected at.</summary>
    static constexpr float minimumOpacity = 0.25f;

    std::vector<Point> points;
    Comparison nearest;
    /// <summary>Map camera position of the last Select.</summary>
    float cameraX{}, cameraY{}, cameraZ{};
    /// <summary>Settlement dot opacity of the last Select, 0 to 1. Objectives ignore it.</summary>
    float dotOpacity = 1.0f;

    /// <summary>Keeps all eligible points in view.</summary>
    /// <param name="targets">False keeps objectives and markers set to Always.</param>
    /// <param name="dots">Settlement dot opacity the PDA multiplies target dots by, 0 to 1.</param>
    void Select(const std::vector<Point>& candidates, float x, float y, float z, float aspect, bool targets = true,
        float dots = 1.0f, MarkerStyle style = MarkerStyle::Adaptive);
    /// <summary>Finds the drawn dot under a ground point, as the camera sees it.</summary>
    /// <param name="x">Ground X the cursor points at.</param>
    /// <param name="y">Ground Y the cursor points at.</param>
    /// <param name="radius">Selection radius in ground units at the cursor.</param>
    /// <returns>The nearest dot drawn at least minimumOpacity within the radius, or null.</returns>
    const Point* Closest(float x, float y, float radius) const;
    float Opacity(float iconX, float iconY);
};

struct MapClock
{
    std::int64_t last{};

    float Step(std::int64_t now, std::int64_t frequency);
};

/// <summary>Loads completion targets once during startup.</summary>
void PrepareTargets(const std::filesystem::path& game, void (*progress)(float));
Targets Remaining() noexcept;
/// <summary>Reads the FogOfWar setting.</summary>
/// <remarks>Startup only. The PDA bundle bakes in the matching zoom limits.</remarks>
void ConfigureFog(const std::filesystem::path& config);
/// <summary>Reads completion marker filters and the All Remaining override.</summary>
/// <returns>True when any changed.</returns>
/// <remarks>Call from the thread that calls Remaining.</remarks>
bool ConfigureFilters(const std::filesystem::path& config);
}
