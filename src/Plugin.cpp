#include "Completion.h"
#include "GpsArrows.h"
#include "Radar.h"
#include "HeatVisibility.h"
#include "JC2Callbacks.h"
#include "JC2Gameplay.h"
#include "JC2GameplayPatches.h"
#include "JC2Logging.h"
#include "JC2Loading.h"
#include "JC2Startup.h"
#include "JC2Handlers.h"
#include "JC2Workers.h"
#include "JC2Settings.h"

#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <exception>
#include <cwchar>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
constexpr DWORD kRegisterCursor = 0x1B5211;
constexpr DWORD kRegisterMethod = 0x69F7B0;
constexpr DWORD kReadNumber = 0x69EE90;
constexpr DWORD kPushNumber = 0x69FB20;
constexpr DWORD kDisplayWidth = 0xC8C684;
constexpr DWORD kDisplayHeight = 0xC8C688;
constexpr DWORD kRadarSlot = 0xAB9138;
constexpr DWORD kRadarUpdate = 0x402D40;
constexpr DWORD kPlaceWaypoint = 0x1E0BD0;
constexpr DWORD kPhysicsWorld = 0xD8FFF4;
constexpr DWORD kCastRay = 0x5A9A50;
constexpr DWORD kInitCollector = 0x5ACCA0;
constexpr DWORD kFilterCollector = 0x1EF990;
constexpr DWORD kCollectorVtable = 0xAB4D74;
constexpr DWORD kRemoveWaypoint = 0x412320;
constexpr DWORD kMap = 0xD90C6C;
maptools::HeatVisibility heatCover;
constexpr DWORD kRadarIconSite = 0x4FDCA1;
constexpr DWORD kRadarIconHide = 0x4FDC74;
constexpr DWORD kRadarIconKeep = 0x4FDCA6;
constexpr DWORD kSignalSite = 0x584A14;
constexpr DWORD kSignalResume = 0x584A1C;
constexpr DWORD kSignalLimit = 0xEBC2E8;
constexpr DWORD kArrowUpdateSite = 0x602DCD;
constexpr DWORD kArrowUpdate = 0x81E680;
constexpr DWORD kArrowHide = 0x6ED8A0;
constexpr DWORD kCreateArrows = 0x7DDDD0;
constexpr DWORD kPlaceArrow = 0x7B5D30;
constexpr DWORD kActivateObject = 0x878D40;

using Method = int(__cdecl*)(void*);
using Register = void(__cdecl*)(void*, const char*, Method);
using ReadNumber = float(__cdecl*)(void*, int, float);
using PushNumber = void(__cdecl*)(void*, float);

BYTE* image;
LONG initialized;
jc2::logging::Live mapLog;
jc2::LiveSettings liveSettings{"jc2.panau-map-tools"};
std::filesystem::path gameFolder;
std::atomic<bool> radarEnabled{true};
using maptools::MarkerStyle;
std::atomic<MarkerStyle> mapStyle{MarkerStyle::Adaptive}, radarStyle{MarkerStyle::Adaptive};
std::atomic<bool> factionSignal{true};
std::atomic<bool> snapToDots{true};
std::atomic<bool> preciseHover{true};
std::atomic<bool> fastTravel{true};
std::atomic<bool> rooftopMarkers{true};
std::atomic<bool> wrongWayArrows{true};
std::atomic<int> lookAheadSeconds{6};
/// <remarks>Metres from the GPS marker at which arriving clears it. Zero keeps the marker.</remarks>
std::atomic<int> arrivalRadius{75};
std::mutex waypointLock;
bool waypointNeedsSurface;
bool mapGameplayReady;
float waypointX, waypointZ;

struct MapCompletion
{
    std::vector<maptools::Point> world;
    std::vector<maptools::Point> centered;
    std::vector<maptools::Point> factionItems;
    std::vector<maptools::FactionOwner> factionOwners;
    std::unordered_set<std::uint64_t> shownFactionIcons;
    unsigned outsideRemaining{};
    unsigned outsideTargets{};
    unsigned limbosRemaining{};
    unsigned liveCompleted{};
    bool valid{};
};

// A GPS marker placed by snapping to a dot, in game world X and Z.
struct Snag
{
    bool active{};
    float x{}, z{};
    maptools::Dot kind{};
    ULONGLONG placed{};
};

std::mutex snagLock;
Snag snag;

std::atomic<std::shared_ptr<const MapCompletion>> mapCompletion;

struct Settings
{
    bool radar, signal, snap, hover, travel, rooftop, logging, wrongWay;
    int lookAhead;
    MarkerStyle mapMarkers, radarMarkers;
};

std::filesystem::path SettingsPath()
{
    return jc2::SettingsFile(gameFolder, "jc2.panau-map-tools", L"JC2PanauMapTools.ini");
}

Settings ReadSettings(const std::filesystem::path& config)
{
    const auto read = [&](const wchar_t* key) { return GetPrivateProfileIntW(L"Map", key, 1, config.c_str()) == 1; };
    const auto style = [&](const wchar_t* key) {
        const auto value = GetPrivateProfileIntW(L"Map", key, 2, config.c_str());
        return value < 2 ? static_cast<MarkerStyle>(value) : MarkerStyle::Adaptive;
    };
    // Older releases kept these two options in separate INIs.
    const auto legacy = [&](const wchar_t* key, const wchar_t* option) {
        const int fallback = GetPrivateProfileIntW(L"Map", key, 1, (gameFolder / option).c_str()) == 1;
        return GetPrivateProfileIntW(L"Map", key, fallback, config.c_str()) == 1;
    };
    return {read(L"RadarDots"), GetPrivateProfileIntW(L"Map", L"FactionSignal", 1, config.c_str()) != 0,
        GetPrivateProfileIntW(L"Map", L"SnapToDots", 1, config.c_str()) != 0,
        GetPrivateProfileIntW(L"Map", L"PreciseHover", 1, config.c_str()) != 0,
        legacy(L"FastTravel", L"JC2PanauMapTools\\FastTravel.ini"),
        legacy(L"RooftopMarkers", L"JC2PanauMapTools\\RooftopMarkers.ini"),
        jc2::logging::Enabled(config.c_str(), L"Map"),
        GetPrivateProfileIntW(L"Map", L"WrongWayArrows", 1, config.c_str()) != 0,
        std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Map", L"GpsLookAhead", 6, config.c_str())), 0, 20),
        style(L"MapMarkers"), style(L"RadarMarkers")};
}

void Configure()
{
    wchar_t file[MAX_PATH];
    const auto length = GetModuleFileNameW(nullptr, file, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return;
    gameFolder = std::filesystem::path(file).parent_path();
    const auto config = SettingsPath();
    maptools::ConfigureFog(config);
    maptools::ConfigureFilters(config);
    const auto settings = ReadSettings(config);
    radarEnabled = settings.radar;
    mapStyle = settings.mapMarkers;
    radarStyle = settings.radarMarkers;
    factionSignal = settings.signal;
    snapToDots = settings.snap;
    preciseHover = settings.hover;
    fastTravel = settings.travel;
    rooftopMarkers = settings.rooftop;
    wrongWayArrows = settings.wrongWay;
    lookAheadSeconds = settings.lookAhead;
    arrivalRadius = static_cast<int>(GetPrivateProfileIntW(L"Map", L"ClearOnArrival", 75, config.c_str()));
    mapLog.Begin((gameFolder / L"PanauMapTools.log").c_str(), settings.logging);
}

void Log(const char* message)
{
    mapLog.Write(message);
}

bool LoadTargets()
{
    try
    {
        jc2::SetLoadingProgress(0, "Reading Map Targets");
        if (!maptools::LoadRadarSprite(gameFolder))
            Log("Could not load the radar icon. Using plain dots.");
        maptools::PrepareTargets(gameFolder, [](float fraction) { jc2::SetLoadingProgress(fraction); });
        jc2::SetLoadingProgress(1.0f);
        Log("Loaded completion targets from the world map.");
        return true;
    }
    catch (const std::exception& error)
    {
        Log(error.what());
        return false;
    }
}

/// Returns where the CALL at a site leads, or stock when the site holds another instruction.
/// <remarks>Logs a line when another mod's hook already owns the call.</remarks>
BYTE* ChainCall(BYTE* site, BYTE* stock, const char* name)
{
    BYTE* target = stock;
    if (*site == 0xE8)
    {
        std::int32_t displacement{};
        std::memcpy(&displacement, site + 1, sizeof(displacement));
        target = site + 5 + displacement;
    }
    if (target != stock)
    {
        char message[128];
        sprintf_s(message, "The %s call at %p already leads to %p. Chained to it.", name, site, target);
        Log(message);
    }
    return target;
}

/// Callees the hooks forward to: the stock function, or another mod's hook found at the site.
BYTE* nextRegister;
BYTE* nextPlaceWaypoint;
BYTE* nextRadarUpdate;
BYTE* nextArrowUpdate;
BYTE* nextArrowHide[3];

const wchar_t* StartupLog()
{
    return mapLog.Enabled() ? mapLog.Path() : nullptr;
}

bool WaypointSurface(float x, float z, float& altitude)
{
    struct Vector { float x, y, z; };
    struct Ray { Vector origin, direction; };
    struct Hit
    {
        const void* object{};
        Vector normal{};
        float fraction{1.0f};
        std::array<DWORD, 7> details{0, 0, ~0u, ~0u, ~0u, ~0u, ~0u};
    } hit;
    static_assert(offsetof(Hit, fraction) == 0x10);
    using Init = void*(__thiscall*)(void*, void*, void*, void*);
    using Filter = void(__thiscall*)(void*, unsigned);
    using Cast = bool(__thiscall*)(void*, const Ray*, float, float, Hit*, void*, int, int, unsigned);

    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(altitude))
        return false;
    __try
    {
        auto* world = *reinterpret_cast<void**>(image + kPhysicsWorld);
        if (!world)
            return false;
        alignas(16) BYTE collector[0xA0]{};
        reinterpret_cast<Init>(image + kInitCollector)(collector, nullptr, nullptr, nullptr);
        const auto* table = image + kCollectorVtable;
        std::memcpy(collector, &table, sizeof(table));
        reinterpret_cast<Filter>(image + kFilterCollector)(collector, 0);
        const float top = std::max(3000.0f, altitude + 100.0f);
        const float depth = top + 256.0f;
        const Ray ray{{x, top, z}, {0, -1, 0}};
        const auto cast = reinterpret_cast<Cast>(image + kCastRay);
        if (!cast(world, &ray, 0.0f, depth, &hit, collector, 0, 0, 0) ||
            !(hit.fraction >= 0.0f && hit.fraction < 1.0f && hit.normal.y > 0.0f))
            return false;
        altitude = top - depth * hit.fraction + 0.5f;
        return true;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

void __fastcall PlaceWaypoint(void* game, void*, float x, float z, float altitude)
{
    const jc2::HandlerScope handler("PanauMapTools::PlaceWaypoint");
    const std::lock_guard lock(waypointLock);
    using Place = void(__thiscall*)(void*, float, float, float);
    reinterpret_cast<Place>(nextPlaceWaypoint)(game, x, z, altitude);
    waypointNeedsSurface = rooftopMarkers;
    waypointX = x;
    waypointZ = z;
}

bool ResolveNearbyWaypoint()
{
    __try
    {
        auto* map = *reinterpret_cast<BYTE**>(image + 0xD90C6C);
        auto* marker = map ? map + 0x54 : nullptr;
        if (!marker || !(*reinterpret_cast<const DWORD*>(marker + 0x30) & 4))
            return true;
        const auto* world = *reinterpret_cast<const BYTE* const*>(image + 0xD919F4);
        const auto* camera = world ? *reinterpret_cast<const float* const*>(world + 0x10) : nullptr;
        const auto* point = reinterpret_cast<const float*>(marker + 0x10);
        if (point[0] != waypointX || point[2] != waypointZ)
            return true;
        if (!camera || !(std::hypot(point[0] - camera[0x54 / 4], point[2] - camera[0x5C / 4]) <= 120.0f))
            return false;
        float altitude = point[1];
        if (!WaypointSurface(point[0], point[2], altitude))
            return false;
        if (std::abs(std::max(altitude, 200.0f) - point[1]) > 0.5f)
        {
            using Place = void(__thiscall*)(void*, float, float, float);
            reinterpret_cast<Place>(image + kPlaceWaypoint)(nullptr, point[0], point[2], altitude);
            Log("Updated GPS marker height on the static surface during gameplay.");
        }
        return true;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

// Returns 1 for an active marker at the position, 0 for a moved or cleared marker and -1 if unreadable.
int ReadWaypoint(float x, float z)
{
    __try
    {
        auto* map = *reinterpret_cast<BYTE**>(image + kMap);
        if (!map)
            return -1;
        const auto* marker = map + 0x54;
        if (!(*reinterpret_cast<const DWORD*>(marker + 0x30) & 4))
            return 0;
        const auto* point = reinterpret_cast<const float*>(marker + 0x10);
        return std::abs(point[0] - x) <= 1.0f && std::abs(point[2] - z) <= 1.0f ? 1 : 0;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return -1;
    }
}

bool RemoveWaypoint()
{
    __try
    {
        auto* map = *reinterpret_cast<BYTE**>(image + kMap);
        if (!map)
            return false;
        using Remove = void(__thiscall*)(void*);
        reinterpret_cast<Remove>(image + kRemoveWaypoint)(map + 0x54);
        return true;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

void CheckSnag(const MapCompletion& completion)
{
    const std::lock_guard lock(snagLock);
    // The PDA places the marker after the snap request returns.
    if (!snag.active || !completion.valid || GetTickCount64() - snag.placed < 1000)
        return;
    // Objectives can move, so a marker snapped to one stays until the player removes it.
    if (snag.kind == maptools::Dot::Objective)
    {
        snag.active = false;
        return;
    }
    const int waypoint = ReadWaypoint(snag.x, snag.z);
    if (waypoint < 0)
        return;
    char message[192];
    if (!waypoint)
    {
        snag.active = false;
        sprintf_s(message, "Released the snapped GPS marker at (%.1f, %.1f) after it moved or was removed.", snag.x, snag.z);
        Log(message);
        return;
    }
    // Catalog coordinates are world X and Z plus 16384.
    const float x = snag.x + 16384;
    const float y = snag.z + 16384;
    const auto& points = snag.kind == maptools::Dot::Faction ? completion.factionItems : completion.world;
    const bool remaining = std::ranges::any_of(points, [&](const maptools::Point& point) {
        return point.kind == snag.kind && std::abs(point.x - x) <= 1.0f && std::abs(point.y - y) <= 1.0f;
    });
    if (remaining)
        return;
    snag.active = false;
    const bool removed = RemoveWaypoint();
    sprintf_s(message, removed ? "Removed the GPS marker at (%.1f, %.1f). Its %s target was collected or destroyed." :
        "Could not remove the GPS marker at (%.1f, %.1f) after its %s target was completed.", snag.x, snag.z,
        snag.kind == maptools::Dot::Faction ? "faction item" : snag.kind == maptools::Dot::Resource ? "pickup" :
        snag.kind == maptools::Dot::SAM ? "SAM" : snag.kind == maptools::Dot::Limbo ? "Bridge Limbo" : "destructible");
    Log(message);
}

/// <summary>Applies the settings saved in the Mods menu since the previous call.</summary>
/// <remarks>Game window thread only, during gameplay. FogOfWar and the PDA bundle settings apply at startup.</remarks>
void RefreshSettings()
{
    if (!liveSettings.Changed())
        return;
    const auto config = SettingsPath();
    const bool filters = maptools::ConfigureFilters(config);
    const auto settings = ReadSettings(config);
    std::string changes;
    const auto apply = [&](std::atomic<bool>& value, bool next, const char* key) {
        if (value.exchange(next) != next)
            changes += std::string(changes.empty() ? "" : ", ") + key + "=" + (next ? "1" : "0");
    };
    apply(radarEnabled, settings.radar, "RadarDots");
    if (mapStyle.exchange(settings.mapMarkers) != settings.mapMarkers)
        changes += std::string(changes.empty() ? "" : ", ") + "MapMarkers=" + std::to_string(static_cast<int>(settings.mapMarkers));
    if (radarStyle.exchange(settings.radarMarkers) != settings.radarMarkers)
        changes += std::string(changes.empty() ? "" : ", ") + "RadarMarkers=" + std::to_string(static_cast<int>(settings.radarMarkers));
    apply(factionSignal, settings.signal, "FactionSignal");
    apply(snapToDots, settings.snap, "SnapToDots");
    apply(preciseHover, settings.hover, "PreciseHover");
    apply(fastTravel, settings.travel, "FastTravel");
    apply(rooftopMarkers, settings.rooftop, "RooftopMarkers");
    apply(wrongWayArrows, settings.wrongWay, "WrongWayArrows");
    const auto arrival = static_cast<int>(GetPrivateProfileIntW(L"Map", L"ClearOnArrival", 75, config.c_str()));
    if (arrivalRadius.exchange(arrival) != arrival)
        changes += std::string(changes.empty() ? "" : ", ") + "ClearOnArrival=" + std::to_string(arrival);
    if (lookAheadSeconds.exchange(settings.lookAhead) != settings.lookAhead)
        changes += std::string(changes.empty() ? "" : ", ") + "GpsLookAhead=" + std::to_string(settings.lookAhead);
    if (filters)
        changes += std::string(changes.empty() ? "" : ", ") + "FactionItems=" +
            std::to_string(GetPrivateProfileIntW(L"Map", L"FactionItems", 4, config.c_str())) +
            ", OutsideItems=" + std::to_string(GetPrivateProfileIntW(L"Map", L"OutsideItems", 4, config.c_str())) +
            ", OutsideTargets=" + std::to_string(GetPrivateProfileIntW(L"Map", L"OutsideTargets", 4, config.c_str())) +
            ", BridgeLimbos=" + std::to_string(GetPrivateProfileIntW(L"Map", L"BridgeLimbos", 4, config.c_str())) +
            ", ObjectiveMarkers=" + std::to_string(GetPrivateProfileIntW(L"Map", L"ObjectiveMarkers", 1, config.c_str())) +
            ", ShowSAMs=" + std::to_string(GetPrivateProfileIntW(L"Map", L"ShowSAMs", 1, config.c_str()));
    const bool logging = mapLog.Enabled();
    if (logging != settings.logging)
        changes += std::string(changes.empty() ? "" : ", ") + "Logging=" + (settings.logging ? "1" : "0");
    if (settings.logging)
        mapLog.Enable(true);
    if (!changes.empty())
        Log(("Applied saved settings: " + changes + ".").c_str());
    mapLog.Enable(settings.logging);
}

/// <summary>Logs the map icons hidden from the PDA when their types or flags change, at most every two seconds.</summary>
void LogRadarOnlyIcons(std::vector<maptools::IconGroup> groups)
{
    static std::vector<maptools::IconGroup> previous;
    static ULONGLONG nextLog;
    const auto now = GetTickCount64();
    if (!mapLog.Enabled() || now < nextLog)
        return;
    std::ranges::sort(groups, {}, [](const auto& group) { return std::tuple(group.type, group.iconFlags, group.infoFlags); });
    if (groups == previous)
        return;
    previous = groups;
    nextLog = now + 2000;
    std::string message = "Radar-only map icons (type, icon flags, info flags, count):";
    for (const auto& group : groups)
    {
        char entry[64];
        sprintf_s(entry, " %u/%08X/%08X x%u%s", group.type, group.iconFlags, group.infoFlags, group.count,
            group.type >= 8 && group.type <= 10 ? " faction" : (group.infoFlags & 0x10) ? " objective" : "");
        message += entry;
    }
    if (groups.empty())
        message += " none";
    Log((message + ".").c_str());
}

bool ReadCamera(float& x, float& z)
{
    __try
    {
        const auto* world = *reinterpret_cast<const BYTE* const*>(image + 0xD919F4);
        const auto* camera = world ? *reinterpret_cast<const float* const*>(world + 0x10) : nullptr;
        if (!camera)
            return false;
        x = camera[0x54 / 4];
        z = camera[0x5C / 4];
        return std::isfinite(x) && std::isfinite(z);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

/// <summary>Logs the faction item nearest the camera within 1 km and its owner settlement when either changes.</summary>
void LogNearestFactionItem(const MapCompletion& completion)
{
    static maptools::FactionOwner previous{};
    float x, z;
    if (!mapLog.Enabled() || !ReadCamera(x, z))
        return;
    const maptools::FactionOwner* nearest = nullptr;
    float best = 1000.0f * 1000.0f;
    for (const auto& item : completion.factionOwners)
    {
        const float dx = item.x - 16384 - x;
        const float dz = item.y - 16384 - z;
        if (dx * dx + dz * dz < best)
        {
            best = dx * dx + dz * dz;
            nearest = &item;
        }
    }
    if (!nearest || (nearest->x == previous.x && nearest->y == previous.y && nearest->settlement == previous.settlement &&
        nearest->done == previous.done && nearest->total == previous.total && nearest->completed == previous.completed &&
        nearest->shown == previous.shown))
        return;
    previous = *nearest;
    char message[256];
    sprintf_s(message, "Faction item at (%.1f, %.1f), %.0f m away, %s. Owner settlement %08X, %s, %u of %u targets, %s.",
        nearest->x - 16384, nearest->y - 16384, std::sqrt(best), nearest->shown ? "shown" : "hidden", nearest->settlement,
        nearest->discovered ? "discovered" : "undiscovered", nearest->done, nearest->total,
        nearest->completed ? "checkmark" : "no checkmark");
    Log(message);
}

/// <summary>Logs each settlement whose PDA progress or checkmark changed since the previous snapshot.</summary>
void LogSettlements(const std::vector<maptools::SettlementStatus>& settlements)
{
    static std::unordered_map<std::uint32_t, maptools::SettlementStatus> previous;
    if (!mapLog.Enabled())
        return;
    for (const auto& settlement : settlements)
    {
        auto& last = previous[settlement.id];
        if (last == settlement)
            continue;
        last = settlement;
        char message[160];
        sprintf_s(message, "Settlement %08X %s, %u of %u required targets, %s.", settlement.id,
            settlement.discovered ? "discovered" : "undiscovered", settlement.done, settlement.total,
            settlement.completed ? "checkmark" : "no checkmark");
        Log(message);
    }
}

bool ReadArrival(float& ricoX, float& ricoZ, float& markX, float& markZ, bool& marked)
{
    __try
    {
        const auto* manager = *reinterpret_cast<const BYTE* const*>(image + 0xD8FB24);
        const auto* player = manager ? *reinterpret_cast<const BYTE* const*>(manager + 0x3570) : nullptr;
        const auto* actor = player ? *reinterpret_cast<const BYTE* const*>(player + 0x48) : nullptr;
        const auto* map = *reinterpret_cast<const BYTE* const*>(image + kMap);
        if (!actor || !map)
            return false;
        ricoX = *reinterpret_cast<const float*>(actor + 0x18C);
        ricoZ = *reinterpret_cast<const float*>(actor + 0x194);
        const auto* marker = map + 0x54;
        marked = (*reinterpret_cast<const DWORD*>(marker + 0x30) & 4) != 0;
        markX = *reinterpret_cast<const float*>(marker + 0x10);
        markZ = *reinterpret_cast<const float*>(marker + 0x18);
        return std::isfinite(ricoX) && std::isfinite(ricoZ);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

/// Clears the GPS marker once Rico arrives within the arrival radius after being away from it.
/// <remarks>Game window thread only. A marker placed within the radius waits until Rico has left it.</remarks>
void CheckArrival()
{
    static bool tracking{}, armed{};
    static float trackedX{}, trackedZ{};
    const int radius = arrivalRadius.load();
    float ricoX, ricoZ, markX, markZ;
    bool marked{};
    if (radius <= 0 || !ReadArrival(ricoX, ricoZ, markX, markZ, marked) || !marked)
    {
        tracking = false;
        return;
    }
    if (!tracking || std::abs(markX - trackedX) > 1.0f || std::abs(markZ - trackedZ) > 1.0f)
    {
        tracking = true;
        armed = false;
        trackedX = markX;
        trackedZ = markZ;
    }
    const float distance = std::hypot(ricoX - markX, ricoZ - markZ);
    if (distance > radius + 25.0f)
        armed = true;
    else if (armed && distance <= radius)
    {
        tracking = false;
        char message[160];
        sprintf_s(message, RemoveWaypoint() ? "Cleared the GPS marker at (%.1f, %.1f) on arrival, %.0f m away." :
            "Could not clear the GPS marker at (%.1f, %.1f) on arrival, %.0f m away.", markX, markZ, distance);
        Log(message);
    }
}

bool __cdecl PollMapState(const MSG*)
{
    static ULONGLONG nextCompletion{};
    if (!mapGameplayReady || !jc2::ReadGameplayState(image).Active())
        return true;

    RefreshSettings();
    CheckArrival();
    const auto now = GetTickCount64();
    if (now >= nextCompletion)
    {
        nextCompletion = now + (radarEnabled ? 500 : 1000);
        try
        {
            auto targets = maptools::Remaining();
            auto completion = std::make_shared<MapCompletion>();
            completion->world = std::move(targets.points);
            completion->factionItems = std::move(targets.factionItems);
            completion->factionOwners = std::move(targets.factionOwners);
            completion->shownFactionIcons = std::move(targets.shownFactionIcons);
            completion->outsideRemaining = targets.outsideRemaining;
            completion->outsideTargets = targets.outsideTargets;
            completion->limbosRemaining = targets.limbosRemaining;
            completion->liveCompleted = targets.liveCompleted;
            if (targets.valid)
                LogRadarOnlyIcons(std::move(targets.radarOnlyIcons));
            completion->valid = targets.valid;
            completion->centered = completion->world;
            for (auto& point : completion->centered)
                point.Center();
            CheckSnag(*completion);
            LogNearestFactionItem(*completion);
            if (targets.valid)
                LogSettlements(targets.settlements);
            mapCompletion.store(std::move(completion));
        }
        catch (...)
        {
            Log("Could not refresh completion dots.");
        }
    }
    if (rooftopMarkers)
    {
        const std::unique_lock lock(waypointLock, std::try_to_lock);
        if (lock && waypointNeedsSurface && ResolveNearbyWaypoint())
            waypointNeedsSurface = false;
    }
    return true;
}

bool WatchMapState()
{
    mapGameplayReady = jc2::WatchGameplay("PanauMapTools::MapState",
        [] { mapGameplayReady = false; return true; },
        [] { mapGameplayReady = true; return true; }, StartupLog());
    return mapGameplayReady && jc2::WatchWindow("PanauMapTools::PollMapState", PollMapState, 500);
}

bool InstallWaypointSurface()
{
    constexpr DWORD site = 0xA3ABC3;
    nextPlaceWaypoint = ChainCall(image + (site - 0x400000), image + kPlaceWaypoint, "waypoint placement");
    jc2::Patch sites[]{
        {site, reinterpret_cast<const void*>(&PlaceWaypoint), 0xE8, {}, 5},
    };
    jc2::HookTiming timing;
    return jc2::WriteGameplayPatches(image, sites, true, timing);
}

// Returns true for a present faction item icon the map tools treat as a dot.
bool ReadFactionIcon(const BYTE* icon, std::uint64_t& key)
{
    __try
    {
        const auto* info = *reinterpret_cast<const BYTE* const*>(icon + 8);
        if (!info)
            return false;
        const auto type = *reinterpret_cast<const WORD*>(info + 4);
        if (type < 8 || type > 10 || (*reinterpret_cast<const DWORD*>(icon + 0x30) & 0x25) != 0x24 ||
            (*reinterpret_cast<const DWORD*>(info + 0xC) & 4))
            return false;
        key = maptools::IconKey(*reinterpret_cast<const float*>(icon + 0x10), *reinterpret_cast<const float*>(icon + 0x18));
        return true;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

bool __cdecl HideRadarIcon(const BYTE* icon)
{
    static unsigned shown, hidden;
    static ULONGLONG nextLog;
    std::uint64_t key;
    if (!ReadFactionIcon(icon, key))
        return false;
    const auto completion = mapCompletion.load();
    // Keep stock behaviour until the first snapshot of the save.
    const bool hide = completion && completion->valid && !completion->shownFactionIcons.contains(key);
    ++(hide ? hidden : shown);
    const auto now = GetTickCount64();
    if (mapLog.Enabled() && now >= nextLog)
    {
        char message[128];
        sprintf_s(message, "Radar faction item icons since the last report: %u shown, %u hidden.", shown, hidden);
        Log(message);
        shown = hidden = 0;
        nextLog = now + 5000;
    }
    return hide;
}

DWORD radarIconHide, radarIconKeep;

// Replaces the first instruction after the radar's present check. ESI is the map icon.
__declspec(naked) void RadarIconFilter()
{
    __asm
    {
        pushad
        push esi
        call HideRadarIcon
        add esp, 4
        test al, al
        popad
        jnz hide
        movq xmm0, qword ptr [esi + 0x10]
        jmp dword ptr [radarIconKeep]
    hide:
        jmp dword ptr [radarIconHide]
    }
}

bool InstallRadarIconFilter()
{
    radarIconHide = reinterpret_cast<DWORD>(image + (kRadarIconHide - 0x400000));
    radarIconKeep = reinterpret_cast<DWORD>(image + (kRadarIconKeep - 0x400000));
    jc2::Patch sites[]{
        {kRadarIconSite, reinterpret_cast<const void*>(&RadarIconFilter), 0xE9, {}, 5},
    };
    jc2::HookTiming timing;
    const bool installed = jc2::WriteGameplayPatches(image, sites, true, timing);
    Log(installed ? "Installed the radar faction item filter." : "Could not write the radar faction item filter.");
    return installed;
}

float signalDistance;
DWORD signalLimit, signalResume;

/// <summary>Combines the stock collectible signal with the nearest visible faction item.</summary>
/// <param name="player">Player world position.</param>
/// <param name="stock">Squared distance to the nearest stock collectible, or FLT_MAX.</param>
/// <returns>The squared distance the signal strength uses.</returns>
float __cdecl SignalDistance(const float* player, float stock)
{
    float faction = FLT_MAX;
    if (factionSignal)
    {
        // Faction points only include items the FactionItems setting shows.
        if (const auto completion = mapCompletion.load(); completion && completion->valid)
            for (const auto& point : completion->world)
            {
                if (point.kind != maptools::Dot::Faction)
                    continue;
                const float dx = point.x - 16384 - player[0];
                const float dz = point.y - 16384 - player[2];
                faction = std::min(faction, dx * dx + dz * dz);
            }
    }
    const float used = std::min(stock, faction);
    static ULONGLONG nextLog;
    const auto now = GetTickCount64();
    if (mapLog.Enabled() && now >= nextLog)
    {
        const auto metres = [](float squared) { return squared < FLT_MAX ? std::sqrt(squared) : -1.0f; };
        char message[192];
        sprintf_s(message, "Collectible signal distances: stock %.1f m, nearest faction item %.1f m, used %.1f m. -1 is none.",
            metres(stock), metres(faction), metres(used));
        Log(message);
        nextLog = now + 2000;
    }
    return used;
}

// Replaces the reload of the search limit after the stock collectible scan. XMM1 holds the nearest squared distance.
__declspec(naked) void SignalFilter()
{
    __asm
    {
        pushad
        sub esp, 4
        movss dword ptr [esp], xmm1
        lea eax, [ebp - 0x10]
        push eax
        call SignalDistance
        add esp, 8
        fstp dword ptr [signalDistance]
        popad
        movss xmm1, dword ptr [signalDistance]
        mov eax, dword ptr [signalLimit]
        movss xmm0, dword ptr [eax]
        jmp dword ptr [signalResume]
    }
}

bool InstallSignalFilter()
{
    signalLimit = reinterpret_cast<DWORD>(image + (kSignalLimit - 0x400000));
    signalResume = reinterpret_cast<DWORD>(image + (kSignalResume - 0x400000));
    jc2::Patch sites[]{
        {kSignalSite, reinterpret_cast<const void*>(&SignalFilter), 0xE9, {}, 5},
    };
    jc2::HookTiming timing;
    const bool installed = jc2::WriteGameplayPatches(image, sites, true, timing);
    Log(installed ? "Installed the faction item collectible signal." : "Could not write the faction item signal.");
    return installed;
}

struct RadarFrame
{
    maptools::Radar view;
    std::shared_ptr<const std::vector<maptools::Point>> points;
    ULONGLONG updated{};
};

RadarFrame radar;
std::mutex radarLock;

void __cdecl DrawRadar(const jc2::Canvas& canvas)
{
    RadarFrame frame;
    {
        const std::lock_guard lock(radarLock);
        frame = radar;
    }
    jc2::Placement rect{};
    const auto now = GetTickCount64();
    if (heatCover.Covered() || !frame.points || now - frame.updated > 125 || !frame.view.Place(canvas.width, canvas.height, rect))
        return;
    static maptools::Radar::Pixels pixels;
    static std::uint64_t revision{};
    const auto count = frame.view.Paint(*frame.points, pixels, radarStyle.load());
    const bool drawn = count && canvas.Draw(pixels.data(), frame.view.side, frame.view.side, ++revision, rect);
    static ULONGLONG nextLog{};
    if (mapLog.Enabled() && now >= nextLog)
    {
        char message[224];
        sprintf_s(message, "Radar at (%d, %d), %ux%u. Map (%.1f, %.1f), range %.1f, axis (%.2f, %.2f). Drew %u of %zu dots.",
            rect.x, rect.y, rect.width, rect.height, frame.view.x, frame.view.z, frame.view.range,
            frame.view.sine, frame.view.cosine, drawn ? count : 0, frame.points->size());
        Log(message);
        nextLog = now + 5000;
    }
}

bool ReadRadar(maptools::Radar& view, const BYTE* minimap)
{
    __try
    {
        return view.Read(minimap);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

void CaptureRadar(const BYTE* minimap)
{
    static const bool subscribed = [] {
        const auto subscribe = jc2::CanvasProvider();
        const bool ok = subscribe && subscribe("PanauMapTools::DrawRadar", DrawRadar);
        Log(ok ? "Registered the radar overlay." : "Radar dots require Asset Composition 0.7.7 or later.");
        return ok;
    }();
    if (!subscribed)
        return;
    if (!radarEnabled)
    {
        const std::lock_guard lock(radarLock);
        radar = {};
        return;
    }
    // Only the game thread reads the save and minimap. Present receives an immutable snapshot.
    RadarFrame frame;
    const auto now = GetTickCount64();
    if (jc2::ReadGameplayState(image).Interactive() && !heatCover.Covered() && ReadRadar(frame.view, minimap))
    {
        frame.updated = now;
        if (const auto completion = mapCompletion.load())
            frame.points = {completion, &completion->world};
    }
    const std::lock_guard lock(radarLock);
    radar = frame;
}

bool __fastcall UpdateRadar(BYTE* minimap, void*, DWORD tick)
{
    using Update = bool(__thiscall*)(BYTE*, DWORD);
    const bool result = reinterpret_cast<Update>(nextRadarUpdate)(minimap, tick);
    const jc2::HandlerScope handler("PanauMapTools::UpdateRadar");
    try
    {
        CaptureRadar(minimap);
    }
    catch (...)
    {
        Log("Could not refresh radar dots.");
    }
    return result;
}

bool InstallRadar()
{
    auto** slot = reinterpret_cast<void**>(image + kRadarSlot);
    nextRadarUpdate = static_cast<BYTE*>(*slot);
    if (nextRadarUpdate != image + kRadarUpdate)
    {
        char message[96];
        sprintf_s(message, "The minimap slot already leads to %p. Chained to it.", nextRadarUpdate);
        Log(message);
    }
    const bool installed = jc2::ReplaceCallback(slot, nextRadarUpdate, reinterpret_cast<void*>(UpdateRadar));
    Log(installed ? "Installed the radar callback." : "Could not replace the minimap callback.");
    return installed;
}

BYTE* Va(DWORD va)
{
    return image + (va - 0x400000);
}

// The route guide owns three 3D GPS arrow slots of 0x64 bytes from +0x80: near, 75 m back and 75 m on along the route.
constexpr DWORD kGuideSlots = 0x80;
constexpr DWORD kGuidePlayer = 0x58;
constexpr DWORD kGuideState = 0x1CC;
constexpr DWORD kGuideSize = 0x200;
constexpr DWORD kSlotSize = 0x64;
constexpr DWORD kSlotParameter = 0x08;
constexpr DWORD kSlotSegment = 0x0C;
constexpr DWORD kSlotForward = 0x30;
constexpr DWORD kSlotPosition = 0x40;
constexpr DWORD kSlotColour = 0x50;
constexpr DWORD kSlotPlaced = 0x54;
constexpr DWORD kSlotDistance = 0x58;
constexpr DWORD kSlotPending = 0x5C;
constexpr DWORD kSlotRetry = 0x60;
constexpr DWORD kArrowPending = 0x80;
constexpr DWORD kArrowState = 0xC0;
constexpr DWORD kFadeIn = 0, kFadeOut = 1, kShown = 2, kHidden = 3;
constexpr unsigned kExtraBlocks = 3;
constexpr unsigned kExtraArrows = kExtraBlocks * 3;
// Each arrow animates three model instances from +0xC4. An instance tint at +0x28 is RGB plus a blend weight: the
// General shader mixes the lit halo toward RGB by that weight. The stock 0x88 leaves about half the white halo showing.
constexpr DWORD kArrowModels = 0xC4;
constexpr DWORD kModelTint = 0x28;
constexpr BYTE kOrange[4]{0xFF, 0x66, 0x00, 0x88};
constexpr BYTE kRed[4]{0xFF, 0x00, 0x00, 0xF0};
constexpr DWORD kDestinationColour = 2;

struct ArrowSlot
{
    BYTE* arrow{};
    float parameter{}, x{}, y{}, z{}, forwardX{}, forwardZ{};
    DWORD segment{}, colour{};
    bool placed{}, pending{};
};

bool ReadSlot(const BYTE* slot, ArrowSlot& out)
{
    __try
    {
        out.arrow = *reinterpret_cast<BYTE* const*>(slot);
        out.parameter = *reinterpret_cast<const float*>(slot + kSlotParameter);
        out.segment = *reinterpret_cast<const WORD*>(slot + kSlotSegment);
        out.x = *reinterpret_cast<const float*>(slot + kSlotPosition);
        out.y = *reinterpret_cast<const float*>(slot + kSlotPosition + 4);
        out.z = *reinterpret_cast<const float*>(slot + kSlotPosition + 8);
        // The arrow mesh points along its local -Z axis.
        out.forwardX = -*reinterpret_cast<const float*>(slot + kSlotForward);
        out.forwardZ = -*reinterpret_cast<const float*>(slot + kSlotForward + 8);
        out.colour = *reinterpret_cast<const DWORD*>(slot + kSlotColour);
        out.placed = slot[kSlotPlaced] != 0 && out.arrow;
        out.pending = slot[kSlotPending] != 0;
        return std::isfinite(out.x) && std::isfinite(out.z) && std::isfinite(out.forwardX) && std::isfinite(out.forwardZ);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

bool ReadGuide(const BYTE* guide, DWORD& state, float& x, float& z)
{
    __try
    {
        state = *reinterpret_cast<const DWORD*>(guide + kGuideState);
        const auto* player = *reinterpret_cast<const BYTE* const*>(guide + kGuidePlayer);
        if (!player)
            return false;
        x = *reinterpret_cast<const float*>(player + 0x18C);
        z = *reinterpret_cast<const float*>(player + 0x194);
        return std::isfinite(x) && std::isfinite(z);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

bool CreateArrows(BYTE* block)
{
    __try
    {
        using Create = void(__thiscall*)(BYTE*);
        reinterpret_cast<Create>(Va(kCreateArrows))(block);
        return true;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

/// <summary>Moves an arrow slot to a route position with the stock placement, which also sets the stock colour.</summary>
/// <returns>True once placed. The game retries a failed placement a second later.</returns>
bool PlaceArrow(BYTE* guide, float dt, BYTE* slot, DWORD segment, float parameter, float offset)
{
    __try
    {
        using Place = bool(__thiscall*)(BYTE*, float, BYTE*, DWORD, float, float);
        return reinterpret_cast<Place>(Va(kPlaceArrow))(guide, dt, slot, segment, parameter, offset);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

void TintArrow(BYTE* arrow, const BYTE (&colour)[4])
{
    __try
    {
        for (unsigned i = 0; i < 3; ++i)
            std::memcpy(*reinterpret_cast<BYTE**>(arrow + kArrowModels + i * 4) + kModelTint, colour, 4);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
    }
}

/// <summary>Fades an arrow in or out with its own state machine, keeping its placement.</summary>
/// <returns>The arrow state afterwards, or -1 if unreadable.</returns>
int ShowArrow(BYTE* arrow, bool shown)
{
    __try
    {
        auto& state = *reinterpret_cast<DWORD*>(arrow + kArrowState);
        const bool moving = *reinterpret_cast<const float*>(arrow + kArrowPending) != FLT_MAX;
        if (shown && state == kHidden)
        {
            state = kFadeIn;
            using Activate = void(__thiscall*)(BYTE*);
            reinterpret_cast<Activate>(Va(kActivateObject))(arrow);
        }
        else if (shown && state == kFadeOut && !moving)
            state = kFadeIn;
        else if (!shown && (state == kFadeIn || state == kShown))
            state = kFadeOut;
        return static_cast<int>(state);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return -1;
    }
}

/// <summary>Adds arrows beyond the stock pair within the look-ahead distance and turns arrows red when travelling against them.</summary>
/// <remarks>Game thread only. The extra arrows come from the stock arrow factory and live for the session.</remarks>
class GpsArrows
{
public:
    void Update(BYTE* guide, float dt)
    {
        const auto now = GetTickCount64();
        if (now - updated > 500)
            wrongWay.Reset();
        updated = now;
        DWORD state;
        float playerX, playerZ;
        if (!ReadGuide(guide, state, playerX, playerZ))
            return;
        std::array<ArrowSlot, 3> stock{};
        for (unsigned i = 0; i < 3; ++i)
            if (!ReadSlot(guide + kGuideSlots + i * kSlotSize, stock[i]))
                stock[i].placed = false;

        const ArrowSlot* nearest = nullptr;
        float best = FLT_MAX;
        for (const auto& slot : stock)
            if (slot.placed && !slot.pending)
                if (const float distance = std::hypot(slot.x - playerX, slot.z - playerZ); distance < best)
                {
                    best = distance;
                    nearest = &slot;
                }
        wrongWay.Update(playerX, playerZ, dt, nearest ? nearest->forwardX : 0.0f, nearest ? nearest->forwardZ : 0.0f);
        const bool away = wrongWayArrows && wrongWay.Away();
        if (away != wasAway)
        {
            char message[160];
            sprintf_s(message, "GPS travel %s the route. Speed %.1f m/s, heading cosine %.2f, nearest arrow %.0f m.",
                away ? "turned against" : "no longer runs against", wrongWay.Speed(), wrongWay.Heading(),
                nearest ? best : -1.0f);
            Log(message);
            wasAway = away;
        }

        const int seconds = lookAheadSeconds;
        if (seconds > 0 && Ready())
            Follow(guide, dt, stock, state, playerX, playerZ, static_cast<float>(seconds));
        else
            HideExtras();

        Tint(stock, away, playerX, playerZ);
        LogStatus(now, static_cast<float>(seconds));
    }

    /// <summary>Hides the extra arrows when the stock guide hides its own.</summary>
    void Hide(const BYTE* guide)
    {
        DWORD state;
        float x, z;
        if (ReadGuide(guide, state, x, z) && state > 1)
            return;
        HideExtras();
        wrongWay.Reset();
    }

private:
    struct Extra
    {
        BYTE* slot{};
        bool requested{}, eligible{}, shown{}, failed{};
    };

    std::array<Extra, kExtraArrows> extras{};
    maptools::ArrowChain chain{kExtraArrows};
    maptools::WrongWay wrongWay;
    std::vector<std::size_t> moved;
    const void* nearArrow{};
    const void* aheadArrow{};
    const void* behindArrow{};
    DWORD anchorSegment{0xFFFF};
    float anchorParameter{};
    maptools::RouteOrder order;
    std::vector<BYTE*> red, nextRed;
    bool created{}, creationFailed{}, wasAway{};
    float range{}, speed{};
    ULONGLONG updated{}, nextStatus{};

    bool Ready()
    {
        if (created || creationFailed)
            return created;
        for (unsigned block = 0; block < kExtraBlocks; ++block)
        {
            auto* guide = new BYTE[kGuideSize]{};
            if (!CreateArrows(guide))
            {
                creationFailed = true;
                Log("Could not create the extra GPS arrows. GPS Look-Ahead keeps the stock arrows.");
                return false;
            }
            for (unsigned i = 0; i < 3; ++i)
            {
                auto* slot = guide + kGuideSlots + i * kSlotSize;
                *reinterpret_cast<WORD*>(slot + kSlotSegment) = 0xFFFF;
                *reinterpret_cast<float*>(slot + kSlotDistance) = FLT_MAX;
                extras[block * 3 + i].slot = slot;
            }
        }
        created = true;
        char message[96];
        sprintf_s(message, "Created %u extra GPS arrows.", kExtraArrows);
        Log(message);
        return true;
    }

    void Follow(BYTE* guide, float dt, const std::array<ArrowSlot, 3>& stock, DWORD state, float playerX, float playerZ,
        float seconds)
    {
        const auto& anchor = stock[0];
        if (!anchor.placed || anchor.pending)
            return;
        // The stock places slot 1 at -75 m and slot 2 at +75 m in route order. Find which points to the destination.
        if (const auto& next = stock[2]; next.placed && !next.pending)
        {
            const float dx = next.x - anchor.x, dz = next.z - anchor.z;
            const float length = std::hypot(dx, dz);
            const float facing = std::hypot(anchor.forwardX, anchor.forwardZ);
            const float cosine = length > 0.0f && facing > 0.0f ?
                (dx * anchor.forwardX + dz * anchor.forwardZ) / (length * facing) : 0.0f;
            const int before = order.Direction();
            if (order.Update(dt, length, cosine))
            {
                char message[160];
                sprintf_s(message, "GPS route order runs %s the destination. Extra arrows use %+.0f m steps. "
                    "Arrow spacing %.0f m, cosine %.2f.", order.Direction() > 0 ? "toward" : "away from",
                    order.Direction() * maptools::kArrowSpacing, length, cosine);
                Log(message);
                if (before)
                    nearArrow = nullptr;
            }
        }
        const int direction = order.Direction();
        if (!direction)
            return;

        const auto& ahead = direction > 0 ? stock[2] : stock[1];
        const auto& behind = direction > 0 ? stock[1] : stock[2];
        const bool anchorMoved = anchor.segment != anchorSegment || anchor.parameter != anchorParameter;
        const auto step = maptools::Classify(anchor.arrow, nearArrow, aheadArrow, behindArrow, anchorMoved);
        chain.Step(step, moved);
        for (const auto index : moved)
        {
            auto* slot = extras[index].slot;
            slot[kSlotPending] = 1;
            *reinterpret_cast<float*>(slot + kSlotRetry) = 0.0f;
            extras[index].requested = true;
            extras[index].failed = false;
        }
        if (step != maptools::ChainStep::None)
        {
            char message[128];
            sprintf_s(message, "GPS arrow chain %s. Placing %zu extra arrows.", step == maptools::ChainStep::Forward ?
                "moved toward the destination" : step == maptools::ChainStep::Backward ? "moved back" : "reset", moved.size());
            Log(message);
        }
        nearArrow = anchor.arrow;
        aheadArrow = ahead.arrow;
        behindArrow = behind.arrow;
        anchorSegment = anchor.segment;
        anchorParameter = anchor.parameter;

        std::array<ArrowSlot, kExtraArrows> placed{};
        for (std::size_t index = 0; index < kExtraArrows; ++index)
        {
            auto& extra = extras[index];
            const auto position = chain.Position(index);
            const float offset = direction * maptools::kArrowSpacing * static_cast<float>(position + 2);
            if (extra.requested)
            {
                if (PlaceArrow(guide, dt, extra.slot, anchor.segment, anchor.parameter, offset))
                    extra.requested = false;
                else if (!extra.failed)
                {
                    extra.failed = true;
                    char message[128];
                    sprintf_s(message, "Could not place extra GPS arrow %zu at %+.0f m. The route may end sooner.", position, offset);
                    Log(message);
                }
            }
            if (!ReadSlot(extra.slot, placed[index]) || extra.requested)
                placed[index].placed = false;
        }

        speed = wrongWay.Speed();
        range = maptools::LookAhead(speed, seconds);
        const bool active = state > 1 && ahead.placed;
        for (const auto index : chain.Order())
        {
            auto& extra = extras[index];
            const auto& slot = placed[index];
            // Placements past the destination stack on the last arrow. Show one arrow per spot.
            bool eligible = active && slot.placed;
            const auto distinct = [&](const ArrowSlot& other) { return std::hypot(other.x - slot.x, other.z - slot.z) > 20.0f; };
            eligible = eligible && distinct(anchor) && distinct(ahead);
            for (const auto earlier : chain.Order())
            {
                if (earlier == index)
                    break;
                eligible = eligible && (!placed[earlier].placed || distinct(placed[earlier]));
            }
            extra.eligible = eligible;
            const float distance = std::hypot(slot.x - playerX, slot.z - playerZ);
            const bool shown = eligible && distance <= range + (extra.shown ? 25.0f : 0.0f);
            if (ShowArrow(slot.arrow, shown) >= 0)
                extra.shown = shown;
        }
    }

    void HideExtras()
    {
        for (auto& extra : extras)
        {
            if (!extra.slot || !extra.shown)
                continue;
            ArrowSlot slot;
            if (ReadSlot(extra.slot, slot) && slot.arrow && ShowArrow(slot.arrow, false) >= 0)
                extra.shown = false;
        }
    }

    /// <summary>Turns the arrows ahead that point back at the player red while travelling against the route.</summary>
    /// <remarks>Arrows behind the player keep the stock orange, and the green destination arrow stays green.</remarks>
    void Tint(const std::array<ArrowSlot, 3>& stock, bool away, float playerX, float playerZ)
    {
        if (!away && red.empty())
            return;
        nextRed.clear();
        const auto apply = [&](const ArrowSlot& slot) {
            if (!slot.placed || slot.colour == kDestinationColour)
                return;
            const auto course = maptools::Course(playerX, playerZ, wrongWay.VelocityX(), wrongWay.VelocityZ(), slot.x, slot.z,
                slot.forwardX, slot.forwardZ);
            const bool now = away && course.oncoming;
            const bool before = std::ranges::find(red, slot.arrow) != red.end();
            // Placement restores the stock tint, so red is written every frame.
            if (now)
            {
                TintArrow(slot.arrow, kRed);
                nextRed.push_back(slot.arrow);
            }
            else if (before)
                TintArrow(slot.arrow, kOrange);
            if (now != before && mapLog.Enabled())
            {
                char message[160];
                sprintf_s(message, "GPS arrow at (%.0f, %.0f) turned %s. %.0f m %s, facing cosine %.2f.", slot.x, slot.z,
                    now ? "red" : "orange", std::fabs(course.along), course.along > 0.0f ? "ahead" : "behind", course.facing);
                Log(message);
            }
        };
        for (const auto& slot : stock)
            apply(slot);
        for (const auto& extra : extras)
        {
            ArrowSlot slot;
            if (extra.slot && ReadSlot(extra.slot, slot))
                apply(slot);
        }
        red.swap(nextRed);
    }

    void LogStatus(ULONGLONG now, float seconds)
    {
        if (!mapLog.Enabled() || now < nextStatus)
            return;
        nextStatus = now + 5000;
        unsigned shown = 0, eligible = 0;
        for (const auto& extra : extras)
        {
            shown += extra.shown;
            eligible += extra.eligible;
        }
        char message[256];
        sprintf_s(message, "GPS arrows: look-ahead %.0f s, %.0f m at %.1f m/s. %u of %u extra arrows shown, %u placed ahead. "
            "Heading cosine %.2f, %s, %zu red.", seconds, range, speed, shown, kExtraArrows, eligible, wrongWay.Heading(),
            wrongWay.Away() ? "against the route" : "along the route", red.size());
        Log(message);
    }
};

GpsArrows gpsArrows;

void __fastcall UpdateGpsArrows(BYTE* guide, void*, float dt, void* position)
{
    using Update = void(__thiscall*)(BYTE*, float, void*);
    reinterpret_cast<Update>(nextArrowUpdate)(guide, dt, position);
    const jc2::HandlerScope handler("PanauMapTools::UpdateGpsArrows");
    try
    {
        gpsArrows.Update(guide, dt);
    }
    catch (...)
    {
        Log("Could not update the GPS arrows.");
    }
}

template<int Site>
void __fastcall HideGpsArrows(BYTE* guide)
{
    using Hide = void(__thiscall*)(BYTE*);
    reinterpret_cast<Hide>(nextArrowHide[Site])(guide);
    const jc2::HandlerScope handler("PanauMapTools::HideGpsArrows");
    gpsArrows.Hide(guide);
}

bool InstallGpsArrows()
{
    constexpr DWORD hideSites[]{0x540566, 0x540597, 0x5405B9};
    nextArrowUpdate = ChainCall(Va(kArrowUpdateSite), Va(kArrowUpdate), "GPS arrow update");
    for (int i = 0; i < 3; ++i)
        nextArrowHide[i] = ChainCall(Va(hideSites[i]), Va(kArrowHide), "GPS arrow hide");
    jc2::Patch sites[]{
        {kArrowUpdateSite, reinterpret_cast<const void*>(&UpdateGpsArrows), 0xE8, {}, 5},
        {hideSites[0], reinterpret_cast<const void*>(&HideGpsArrows<0>), 0xE8, {}, 5},
        {hideSites[1], reinterpret_cast<const void*>(&HideGpsArrows<1>), 0xE8, {}, 5},
        {hideSites[2], reinterpret_cast<const void*>(&HideGpsArrows<2>), 0xE8, {}, 5},
    };
    jc2::HookTiming timing;
    const bool installed = jc2::WriteGameplayPatches(image, sites, true, timing);
    Log(installed ? "Installed the GPS arrow hooks." : "Could not install the GPS arrow hooks.");
    return installed;
}

struct Markers
{
    maptools::VisibleMarkers visible;
    ULONGLONG nextLog{};
    ULONGLONG updated{};

    /// <param name="targets">False at wide zoom. Objectives and Always markers remain.</param>
    /// <param name="dots">Settlement dot opacity, 0 to 1.</param>
    void Update(float x, float y, float z, float small, float large, bool targets, float dots)
    {
        const auto previous = visible.nearest;
        visible.points.clear();
        updated = GetTickCount64();
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || z >= 0)
            return;

        const auto completion = mapCompletion.load();
        if (!completion)
            return;
        const auto& points = completion->centered;

        const auto width = *reinterpret_cast<const DWORD*>(image + kDisplayWidth);
        const auto height = *reinterpret_cast<const DWORD*>(image + kDisplayHeight);
        const float aspect = width && height ? static_cast<float>(width) / static_cast<float>(height) : 16.0f / 9.0f;
        visible.Select(points, x, y, z, aspect, targets, dots, mapStyle.load());
        const auto now = GetTickCount64();
        if (mapLog.Enabled() && now >= nextLog)
        {
            char message[512];
            const auto count = [&](maptools::Dot kind) {
                return std::count_if(visible.points.begin(), visible.points.end(),
                    [kind](const auto& point) { return point.kind == kind; });
            };
            const auto outside = std::count_if(visible.points.begin(), visible.points.end(),
                [](const auto& point) { return point.kind == maptools::Dot::Resource && !point.settlementTarget; });
            sprintf_s(message, "Map camera (%.1f, %.1f, %.1f). Icon scales %.2f, %.2f. Settlement dots %s. "
                "Showing %td pickups (%td outside settlements), %td destructibles, %td SAMs, %td faction items, "
                "%td Bridge Limbos and %td objectives of %zu remaining points. %u outside pickups, %u outside targets and "
                "%u Bridge Limbos remain. Live objects excluded %u completed targets.",
                x, y, z, small, large, targets ? "shown" : "hidden", count(maptools::Dot::Resource), outside,
                count(maptools::Dot::Destructible), count(maptools::Dot::SAM), count(maptools::Dot::Faction),
                count(maptools::Dot::Limbo), count(maptools::Dot::Objective), points.size(), completion->outsideRemaining,
                completion->outsideTargets, completion->limbosRemaining, completion->liveCompleted);
            Log(message);
            if (previous.distanceSquared > visible.tolerance * visible.tolerance)
            {
                sprintf_s(message, "No settlement matched. Closest PDA icon (%.1f, %.1f), catalog center (%.1f, %.1f).",
                    previous.iconX, previous.iconY, previous.centerX, previous.centerY);
                Log(message);
            }
            nextLog = now + 2000;
        }
    }
};

int __cdecl GetMapPoint(void* state)
{
    const jc2::HandlerScope handler("PanauMapTools::GetMapPoint");
    const auto read = reinterpret_cast<ReadNumber>(image + kReadNumber);
    const auto push = reinterpret_cast<PushNumber>(image + kPushNumber);
    static Markers markers;
    static std::mutex mutex;
    const float index = read(state, 2, -5.0f);
    if (index == -6)
    {
        static std::atomic<ULONGLONG> nextTrace{};
        const auto now = GetTickCount64();
        auto next = nextTrace.load();
        if (mapLog.Enabled() && now >= next && nextTrace.compare_exchange_strong(next, now + 1000))
        {
            char message[128];
            sprintf_s(message, "PDA applied %.0f marker meshes. First mesh opacity %.2f, scale %.4f.",
                read(state, 3, 0), read(state, 4, -1), read(state, 5, -1));
            Log(message);
        }
        return 0;
    }
    if (index == -3)
    {
        push(state, preciseHover ? 1.0f : 0.0f);
        return 1;
    }
    if (index == -4)
    {
        float x = read(state, 3, 0);
        float y = read(state, 4, 0);
        const float zoom = read(state, 5, 0);
        const auto height = *reinterpret_cast<const DWORD*>(image + kDisplayHeight);
        float radius = 0;
        size_t candidates = 0;
        bool fresh = false;
        float cameraX{}, cameraY{};
        const maptools::Point* point = nullptr;
        maptools::Point target{};
        if (snapToDots && zoom < 0 && height && std::isfinite(zoom))
        {
            // Screen pixels at 1080p. The dot meshes are about this wide.
            constexpr float pixels = 20.0f;
            radius = -zoom * (32768.0f / 1080.0f / 39800.0f) * pixels;
            const std::lock_guard lock(mutex);
            // The PDA stops refreshing dots outside the map screens. Ignore the last list then.
            fresh = GetTickCount64() - markers.updated <= 500;
            candidates = markers.visible.points.size();
            cameraX = markers.visible.cameraX;
            cameraY = markers.visible.cameraY;
            if (fresh && (point = markers.visible.Closest(x, y, radius)) != nullptr)
                target = *point;
        }
        {
            const std::lock_guard lock(snagLock);
            snag = {point != nullptr, target.x, -target.y, target.kind, GetTickCount64()};
        }
        if (mapLog.Enabled())
        {
            char message[256];
            if (point)
                sprintf_s(message, "Snapped the GPS marker from (%.1f, %.1f) to dot kind %d at (%.1f, %.1f), opacity %.2f. "
                    "Camera (%.1f, %.1f, %.0f), radius %.1f.", x, y, static_cast<int>(target.kind), target.x, target.y,
                    target.opacity, cameraX, cameraY, zoom, radius);
            else
                sprintf_s(message, "Placed the GPS marker at (%.1f, %.1f) without snapping. Zoom %.0f, radius %.1f, %zu dots, %s.",
                    x, y, zoom, radius, candidates, !snapToDots ? "snapping off" : fresh ? "none drawn in range" : "dot list stale");
            Log(message);
        }
        if (point)
        {
            x = target.x;
            y = target.y;
        }
        push(state, x);
        push(state, y);
        return 2;
    }
    if (index == -2)
    {
        static std::atomic<ULONGLONG> nextTrace{};
        const auto now = GetTickCount64();
        auto next = nextTrace.load();
        if (mapLog.Enabled() && now >= next && nextTrace.compare_exchange_strong(next, now + 1000))
        {
            char message[128];
            sprintf_s(message, "Camera Z %.1f. Arrow scale requested %.3f, applied %.3f.",
                read(state, 3, 0), read(state, 4, 0), read(state, 5, 0));
            Log(message);
        }
        return 0;
    }
    if (index == 0 || index == -1)
    {
        const float x = read(state, 3, 0);
        const float y = read(state, 4, 0);
        const float z = index == 0 ? read(state, 5, 0) : 0;
        float value;
        {
            const std::lock_guard lock(mutex);
            if (index == 0)
            {
                try
                {
                    // The PDA passes the settlement dot opacity, which reaches zero at wide zoom.
                    const float dots = read(state, 8, 99);
                    markers.Update(x, y, z, read(state, 6, 0), read(state, 7, 0), dots > 0, dots / 99);
                }
                catch (...)
                {
                    markers.visible.points.clear();
                    Log("Could not refresh completion points.");
                }
                value = static_cast<float>(markers.visible.points.size());
            }
            else
                value = markers.visible.Opacity(x, y);
        }
        push(state, value);
        return 1;
    }
    maptools::Point point{};
    float opacity;
    {
        const std::lock_guard lock(mutex);
        const auto& visible = markers.visible.points;
        if (!(index >= 1 && index <= static_cast<float>(visible.size())) || index != std::floor(index))
            return 0;
        point = visible[static_cast<size_t>(index) - 1];
        opacity = point.DrawOpacity(markers.visible.dotOpacity);
    }
    push(state, point.x);
    push(state, point.y);
    push(state, std::clamp(point.opacity, 0.0f, 1.0f));
    push(state, static_cast<float>(point.kind));
    push(state, 100 * std::clamp(opacity, 0.0f, 1.0f));
    push(state, point.bubble);
    push(state, static_cast<float>(point.slot));
    return 7;
}

int __cdecl MapRadarCover(void* state)
{
    const auto read = reinterpret_cast<ReadNumber>(image + kReadNumber);
    heatCover.Update(read(state, 2, 0));
    return 0;
}

int __cdecl GetMapDelta(void* state)
{
    const jc2::HandlerScope handler("PanauMapTools::GetMapDelta");
    static maptools::MapClock clock;
    static std::mutex mutex;
    float delta;
    {
        const std::lock_guard lock(mutex);
        LARGE_INTEGER now{}, frequency{};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&now);
        delta = clock.Step(now.QuadPart, frequency.QuadPart);
    }
    reinterpret_cast<PushNumber>(image + kPushNumber)(state, delta);
    return 1;
}

bool MapExtractionAllowed(float target)
{
    if (!fastTravel || !(target >= 0 && target < 4096) || std::floor(target) != target)
        return false;
    __try
    {
        const auto* market = *reinterpret_cast<const BYTE* const*>(image + 0xD8FB30);
        const auto* missions = *reinterpret_cast<const BYTE* const*>(image + 0xD919FC);
        const auto* heat = *reinterpret_cast<const BYTE* const*>(image + 0xD91710);
        const auto* manager = *reinterpret_cast<const BYTE* const*>(image + 0xD8FB24);
        const auto* player = manager ? *reinterpret_cast<const BYTE* const*>(manager + 0x3570) : nullptr;
        const auto* actor = player ? *reinterpret_cast<const BYTE* const*>(player + 0x48) : nullptr;
        if (!market || !market[0x16] || market[0x17] || market[0x3E9] ||
            !missions || *reinterpret_cast<const void* const*>(missions + 0xD8) ||
            !heat || *reinterpret_cast<const DWORD*>(heat + 0x84) ||
            !actor || !actor[0x728] || !(*reinterpret_cast<const float*>(actor + 0xE8) > 0.0f))
            return false;

        using FindIcon = const void*(__cdecl*)(int);
        return reinterpret_cast<FindIcon>(image + 0x299510)(static_cast<int>(target)) != nullptr;
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

int __cdecl CanMapExtract(void* state)
{
    const auto read = reinterpret_cast<ReadNumber>(image + kReadNumber);
    const auto push = reinterpret_cast<PushNumber>(image + kPushNumber);
    push(state, MapExtractionAllowed(read(state, 2, -1)) ? 1.0f : 0.0f);
    return 1;
}

void __cdecl RegisterMethods(void* state, const char* name, Method cursor)
{
    const jc2::HandlerScope handler("PanauMapTools::RegisterMethods");
    reinterpret_cast<Register>(nextRegister)(state, name, cursor);
    const auto add = reinterpret_cast<Register>(image + kRegisterMethod);
    add(state, "GetMapPointV2", GetMapPoint);
    add(state, "MapRadarCover", MapRadarCover);
    add(state, "GetMapDelta", GetMapDelta);
    add(state, "CanMapExtract", CanMapExtract);
    Log("Registered the map markers, timing and extraction methods.");
}

}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1))
        return;
    Configure();
    image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    nextRegister = ChainCall(image + kRegisterCursor, image + kRegisterMethod, "Lua cursor registration");
    auto* operand = image + kRegisterCursor + 1;
    const DWORD offset = reinterpret_cast<DWORD>(&RegisterMethods) - reinterpret_cast<DWORD>(operand + 4);
    DWORD protection{};
    if (!VirtualProtect(operand, sizeof(offset), PAGE_EXECUTE_READWRITE, &protection))
    {
        Log("Could not modify the Lua registration call.");
        return;
    }
    std::memcpy(operand, &offset, sizeof(offset));
    DWORD ignored{};
    VirtualProtect(operand, sizeof(offset), protection, &ignored);
    FlushInstructionCache(GetCurrentProcess(), operand, sizeof(offset));
    Log("Installed the map marker callback.");
    Log(InstallWaypointSurface() ? "Installed GPS surface placement." : "Could not install GPS surface placement.");
    jc2::QueueLoadingJob(jc2::LoadingPhase::Startup, "PanauMapTools::LoadTargets", LoadTargets, StartupLog());
    jc2::QueueStartup("PanauMapTools::WatchMapState", WatchMapState, StartupLog());
    jc2::QueueStartup("PanauMapTools::InstallRadar", InstallRadar, StartupLog());
    jc2::QueueStartup("PanauMapTools::InstallRadarIconFilter", InstallRadarIconFilter, StartupLog());
    jc2::QueueStartup("PanauMapTools::InstallSignalFilter", InstallSignalFilter, StartupLog());
    jc2::QueueStartup("PanauMapTools::InstallGpsArrows", InstallGpsArrows, StartupLog());
}
