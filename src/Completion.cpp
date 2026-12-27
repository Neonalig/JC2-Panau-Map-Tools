#include "Completion.h"
#include "Settlements.h"
#include "WorldObjects.h"

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace
{
using Key = std::uint64_t;
using Address = std::uintptr_t;
using Keys = std::unordered_set<Key>;
using maptools::Dot;
/// <summary>When faction items and outside pickups show, by their nearest settlement.</summary>
enum class ItemMode { Never, Discovered, Always, WithSettlementTargets, Completed };
struct CompletionSettings {
    bool fog = true, showSAMs = true, objectives = true;
    ItemMode settlement = ItemMode::WithSettlementTargets;
    ItemMode faction = ItemMode::Completed;
    ItemMode outside = ItemMode::Completed;
    ItemMode outsideTargets = ItemMode::Completed;
    ItemMode limbos = ItemMode::Completed;
} completionSettings;
/// <summary>Static FSM state a SAM site enters when destroyed.</summary>
constexpr Address kSAMDestroyedState = 0xD90918;

struct Entry
{
    Key key;
    DWORD settlement;
    char kind;
    float x, y, centerX, centerY;
    int slot = -1;
};

struct Progress
{
    struct Center { DWORD id; float x, y; unsigned done, total; bool discovered, completed; };
    struct FactionMarker { float x, y; std::uint64_t key; };
    struct ObjectiveMarker { float x, y; };
    Keys resources, triggers, bits, unset;
    Address base{}, liveHead{};
    unsigned liveCompleted{};
    std::unordered_map<DWORD, float> reveal;
    std::unordered_set<DWORD> completedSettlements;
    std::vector<Center> centers;
    std::vector<FactionMarker> factionMarkers;
    std::vector<ObjectiveMarker> objectiveMarkers;
    std::vector<maptools::IconGroup> radarOnlyIcons;
    std::unordered_set<std::uint64_t> shownFactionIcons;
    /// <summary>Catalog settlement IDs. Map icons with other IDs are not settlements. Empty accepts any.</summary>
    std::unordered_set<DWORD> settlements;
};

/// <summary>Remaining targets outside every settlement by setting.</summary>
struct OutsideCounts
{
    unsigned items{}, targets{}, limbos{};
};

struct Catalog
{
    std::vector<Entry> entries;
    std::unordered_set<DWORD> settlements;
};

Catalog targetsCatalog;
std::atomic<bool> catalogReady{};

// Stock target indicator cells in hud_tin_dif.dds.
int MarkerSlot(const jc2::WorldObject& object)
{
    switch (object.pickupKind)
    {
    case jc2::PickupKind::Armor: return 25;
    case jc2::PickupKind::Weapon: return 26;
    case jc2::PickupKind::Vehicle: return 24;
    case jc2::PickupKind::Cash: return 23;
    default: break;
    }
    switch (object.kind)
    {
    case 'I': case 'Y': return 10;
    case 'B': case 'X': return 13;
    default: return -1;
    }
}

Catalog MakeCatalog(const std::vector<jc2::SettlementInfo>& settlements, const std::vector<jc2::WorldObject>& objects)
{
    Catalog result;
    std::unordered_map<DWORD, const jc2::SettlementInfo*> centers;
    for (const auto& site : settlements)
    {
        centers.emplace(site.id, &site);
        result.settlements.insert(site.id);
    }
    result.entries.reserve(objects.size());
    for (const auto& item : objects)
    {
        // Settlement zero is a real location. Only the target kind distinguishes outside items.
        const bool inside = std::string_view("RBIT").find(item.kind) != std::string_view::npos;
        const auto* site = inside ? centers.at(item.settlement) : nullptr;
        result.entries.push_back({(Key{item.iid} << 32) | item.oid, item.settlement, item.kind,
            item.x + 16384, item.z + 16384, (site ? site->x : item.x) + 16384, (site ? site->z : item.z) + 16384,
            MarkerSlot(item)});
    }
    return result;
}

template<class T> T Read(Address address)
{
    return *reinterpret_cast<const T*>(address);
}

// The save serializer walks two MSVC trees. Resource keys are collected on insertion.
// Trigger records also carry a completion byte after the key and the first state flag.
bool ReadTree(Address tree, bool trigger, Keys& keys)
{
    const auto head = Read<Address>(tree + 4);
    const auto count = Read<DWORD>(tree + 8);
    if (!head || count > 65536)
        return false;
    std::vector<Address> pending{Read<Address>(head + 4)};
    DWORD seen = 0;
    while (!pending.empty())
    {
        const auto node = pending.back();
        pending.pop_back();
        if (node == head)
            continue;
        if (!node || ++seen > count)
            return false;
        if (!trigger || Read<BYTE>(node + 0x19) == 1)
            keys.insert(Read<Key>(node + 0x10));
        pending.push_back(Read<Address>(node));
        pending.push_back(Read<Address>(node + 8));
    }
    return seen == count;
}

bool ReadBits(Address storage, Progress& progress)
{
    const auto keys = Read<Address>(storage);
    const auto bits = Read<Address>(storage + 4);
    const auto capacity = Read<DWORD>(storage + 8);
    if (!keys || !bits || !capacity || capacity > 0x2E8C8 / sizeof(Key))
        return false;
    for (DWORD i = 0; i < capacity; ++i)
    {
        const Key key = Read<Key>(keys + i * sizeof(Key));
        if (key == UINT64_MAX)
            continue;
        const bool set = (Read<BYTE>(bits + i / 8) & (1u << (i % 8))) != 0;
        (set ? progress.bits : progress.unset).insert(key);
    }
    return true;
}

// Match the bit each loaded object's save method writes. Unloaded objects use the save table.
bool LiveBit(Address base, Address object, bool& set)
{
    const auto writer = Read<Address>(Read<Address>(object) + 0xac) - base;
    switch (writer)
    {
    case 0x1a7650: set = (Read<BYTE>(object + 0x98) & 1) != 0; break;
    case 0x1fa900: set = Read<BYTE>(object + 0x40) != 0; break;
    case 0x211d00: set = (Read<BYTE>(object + 0x30) & 0x20) != 0; break;
    case 0x2a0200: set = (Read<BYTE>(object + 0xa0) & 1) != 0; break;
    case 0x35bdb0: set = (Read<BYTE>(object + 0x64) & 1) != 0; break;
    case 0x3c16d0: set = (Read<BYTE>(object + 0xbc) & 1) != 0; break;
    case 0x3c54c0: set = Read<BYTE>(object + 0x50) != 0; break;
    case 0x41f980: set = Read<BYTE>(object + 0xd4) != 0; break;
    case 0x4cab50: set = (Read<BYTE>(object + 0x38) & 4) != 0; break;
    // CSAMSite saves its destroyed flag, which loading sets with the destroyed FSM state.
    case 0x1ef890: set = Read<BYTE>(object + 0x3c) != 0 || Read<Address>(object + 0x104) == base + kSAMDestroyedState; break;
    case 0x415400:
    {
        if (const auto state = Read<Address>(object + 0xe4))
        {
            set = Read<BYTE>(state + 0x78) != 0;
            break;
        }
        const auto first = Read<Address>(object + 0xc8);
        const auto end = Read<Address>(object + 0xcc);
        if (!first || end <= first || end - first > 4096 * 8 || (end - first) % 8)
            return false;
        set = true;
        for (auto slot = first; slot < end; slot += 8)
        {
            const auto part = Read<Address>(slot);
            if (part && Read<float>(part + 0xe8) > 0)
            {
                set = false;
                break;
            }
        }
        break;
    }
    default: return false;
    }
    return true;
}

bool LiveCompletion(Address base, Address head, Key key, bool inverted)
{
    // The save manager indexes weak object references by unsigned 64-bit ID.
    __try
    {
        if (!head)
            return false;
        auto node = Read<Address>(head + 4);
        for (int depth = 0; node && node != head && depth < 64; ++depth)
        {
            const auto id = Read<Key>(node + 0x10);
            if (id != key)
            {
                node = Read<Address>(node + (key < id ? 0 : 8));
                continue;
            }
            const auto control = Read<Address>(node + 0x1c);
            const auto object = Read<Address>(node + 0x18);
            bool set{};
            return control && Read<LONG>(control + 4) > 0 && object && Read<Key>(object + 0x24) == key &&
                LiveBit(base, object, set) && set != inverted;
        }
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
    return false;
}

float Reveal(unsigned done, unsigned total, bool fog)
{
    if (!total || done >= total)
        return 0;
    if (!fog)
        return 1;
    const float percent = static_cast<float>(done) * 100.0f / static_cast<float>(total);
    const float t = std::clamp((percent - 50) / 35, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

bool ReadSettlements(Address icons, Address handler, bool strongholds, bool fog, Progress& progress)
{
    const auto start = Read<Address>(icons);
    const auto end = Read<Address>(icons + 4);
    if (end < start || end - start > 4096 * sizeof(Address) || (end - start) % sizeof(Address))
        return false;
    for (auto slot = start; slot < end; slot += sizeof(Address))
    {
        const auto icon = Read<Address>(slot);
        if (!icon)
            continue;
        DWORD id;
        bool discovered;
        if (strongholds)
        {
            const auto info = Read<Address>(icon + 8);
            if (!info || Read<WORD>(info + 4) != 32)
                continue;
            id = Read<DWORD>(icon + 0x20);
            discovered = (Read<DWORD>(icon + 0x30) & 0x24) == 0x24;
        }
        else
        {
            id = Read<DWORD>(icon + 0x54);
            if (id >= Read<DWORD>(handler + 0x14) || id > 4096)
                continue;
            discovered = Read<BYTE>(Read<Address>(handler + 0x18) + id * 0x28 + 8) != 0;
        }
        if (!progress.settlements.empty() && !progress.settlements.contains(id))
            continue;
        const auto done = Read<WORD>(icon + 0x62);
        const auto total = Read<WORD>(icon + 0x60);
        // The PDA draws the completed checkmark from icon flag 0x10. The game sets it once the required
        // count is met or a claimed location loads, which can leave optional targets uncounted.
        const bool completed = discovered && (Read<DWORD>(icon + 0x30) & 0x10) != 0;
        progress.centers.push_back({id, Read<float>(icon + 0x10) + 16384, Read<float>(icon + 0x18) + 16384,
            done, total, discovered, completed});
        if (!discovered)
            continue;
        progress.reveal[id] = Reveal(done, total, fog);
        if (completed)
            progress.completedSettlements.insert(id);
    }
    return true;
}

void CountRadarOnly(Progress& progress, WORD type, DWORD iconFlags, DWORD infoFlags)
{
    for (auto& group : progress.radarOnlyIcons)
        if (group.type == type && group.iconFlags == iconFlags && group.infoFlags == infoFlags)
        {
            ++group.count;
            return;
        }
    progress.radarOnlyIcons.push_back({type, iconFlags, infoFlags, 1});
}

// The PDA lists present icons whose info has flag 4. The radar draws every present icon and pins
// those with info flag 0x10 to its rim, which is how mission objectives and the GPS marker appear.
bool ReadMapIcons(Address icons, Address waypoint, Progress& progress)
{
    const auto start = Read<Address>(icons);
    const auto end = Read<Address>(icons + 4);
    if (end < start || end - start > 4096 * sizeof(Address) || (end - start) % sizeof(Address))
        return false;
    for (auto slot = start; slot < end; slot += sizeof(Address))
    {
        const auto icon = Read<Address>(slot);
        const auto info = icon ? Read<Address>(icon + 8) : 0;
        if (!info || icon == waypoint)
            continue;
        const auto type = Read<WORD>(info + 4);
        const auto flags = Read<DWORD>(icon + 0x30);
        const auto infoFlags = Read<DWORD>(info + 0xC);
        if ((flags & 0x24) != 0x24 || (infoFlags & 4))
            continue;
        CountRadarOnly(progress, type, flags, infoFlags);
        const auto x = Read<float>(icon + 0x10);
        const auto z = Read<float>(icon + 0x18);
        // GetIconInfo maps game icon kinds 8 through 10 to the faction marker.
        if (type >= 8 && type <= 10)
        {
            if (!(flags & 1))
                progress.factionMarkers.push_back({x + 16384, z + 16384, maptools::IconKey(x, z)});
        }
        else if (infoFlags & 0x10)
            progress.objectiveMarkers.push_back({x + 16384, z + 16384});
    }
    return true;
}

bool Snapshot(Address base, bool fog, bool showSAMs, Progress& progress)
{
    // The PDA may still be open while a save is unloaded.
    __try
    {
        progress.base = base;
        progress.liveHead = Read<Address>(base + 0xeaab00);
        const auto save = Read<Address>(base + 0xD8FC34);
        const auto map = Read<Address>(base + 0xD90C6C);
        const auto handler = Read<Address>(base + 0xD90498);
        const auto waypoint = map + 0x54;
        return save && map && handler &&
            ReadSettlements(map + 0x38, handler, false, fog, progress) &&
            ReadSettlements(map + 0x28, handler, true, fog, progress) &&
            ReadMapIcons(map + 0x38, waypoint, progress) && ReadMapIcons(map + 0x28, waypoint, progress) &&
            ReadMapIcons(map + 0x48, waypoint, progress) &&
            ReadTree(save + 0x228, false, progress.resources) &&
            (!showSAMs || ReadTree(save + 0x698 + 0x24, true, progress.triggers)) &&
            ReadBits(save + 0x30, progress);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

/// <summary>The settlement nearest an item, discovered or not.</summary>
const Progress::Center* Owner(const Progress& progress, float x, float y)
{
    const auto distance = [&](const Progress::Center& center) {
        const float dx = center.x - x;
        const float dy = center.y - y;
        return dx * dx + dy * dy;
    };
    const auto owner = std::ranges::min_element(progress.centers, {}, distance);
    return owner == progress.centers.end() ? nullptr : &*owner;
}

/// <summary>Opacity of an item by the progress of its nearest settlement, discovered or not.</summary>
float NearbyOpacity(const Progress& progress, float x, float y, ItemMode mode)
{
    if (mode == ItemMode::Never)
        return 0;
    if (mode == ItemMode::Always)
        return 1;
    const auto* owner = Owner(progress, x, y);
    if (!owner)
        return 0;
    const auto reveal = progress.reveal.find(owner->id);
    if (reveal == progress.reveal.end())
        return 0;
    return mode == ItemMode::Discovered ? 1.0f :
        mode == ItemMode::Completed ? (progress.completedSettlements.contains(owner->id) ? 1.0f : 0.0f) :
        reveal->second;
}

void AddFactionItems(std::vector<maptools::Point>& points, Progress& progress, ItemMode mode)
{
    for (const auto& marker : progress.factionMarkers)
    {
        const float opacity = NearbyOpacity(progress, marker.x, marker.y, mode);
        if (opacity > 0.0f)
        {
            points.push_back({marker.x, marker.y, Dot::Faction, opacity, marker.x, marker.y, false, mode == ItemMode::Always});
            progress.shownFactionIcons.insert(marker.key);
        }
    }
}

/// <summary>Adds remaining pickups, destructibles, SAM sites and Bridge Limbos outside every settlement.</summary>
/// <returns>The remaining outside targets by setting, shown or not.</returns>
OutsideCounts AddOutside(std::vector<maptools::Point>& points, const std::vector<Entry>& catalog,
    Progress& progress, const CompletionSettings& settings)
{
    OutsideCounts remaining;
    for (const auto& row : catalog)
    {
        const Keys* completed;
        Dot kind;
        ItemMode mode;
        unsigned* count;
        switch (row.kind)
        {
        case 'O': completed = &progress.resources; kind = Dot::Resource; mode = settings.outside; count = &remaining.items; break;
        case 'X': completed = &progress.bits; kind = Dot::Destructible; mode = settings.outsideTargets; count = &remaining.targets; break;
        case 'Y': completed = &progress.unset; kind = Dot::Destructible; mode = settings.outsideTargets; count = &remaining.targets; break;
        case 'S':
            if (!settings.showSAMs)
                continue;
            completed = &progress.triggers;
            kind = Dot::SAM;
            mode = settings.outsideTargets;
            count = &remaining.targets;
            break;
        case 'L': completed = &progress.unset; kind = Dot::Limbo; mode = settings.limbos; count = &remaining.limbos; break;
        default: continue;
        }
        if (completed->contains(row.key))
            continue;
        if (row.kind != 'O' && LiveCompletion(progress.base, progress.liveHead, row.key, completed == &progress.unset))
        {
            ++progress.liveCompleted;
            continue;
        }
        ++*count;
        const float opacity = NearbyOpacity(progress, row.x, row.y, mode);
        if (opacity > 0.0f)
            points.push_back({row.x, row.y, kind, opacity, row.x, row.y, false, mode == ItemMode::Always, row.slot});
    }
    return remaining;
}

void AddObjectives(std::vector<maptools::Point>& points, const Progress& progress)
{
    for (const auto& marker : progress.objectiveMarkers)
        points.push_back({marker.x, marker.y, Dot::Objective, 1.0f, marker.x, marker.y, false});
}

std::vector<maptools::Point> Filter(const std::vector<Entry>& catalog, Progress& progress, bool showSAMs = false,
    ItemMode mode = ItemMode::WithSettlementTargets)
{
    std::vector<maptools::Point> points;
    for (const auto& row : catalog)
    {
        const auto found = progress.reveal.find(row.settlement);
        const float opacity = mode == ItemMode::Always ? 1.0f :
            mode == ItemMode::Never || found == progress.reveal.end() ? 0.0f :
            mode == ItemMode::Discovered ? 1.0f :
            mode == ItemMode::Completed ? (progress.completedSettlements.contains(row.settlement) ? 1.0f : 0.0f) :
            found->second;
        if (opacity <= 0)
            continue;
        const Keys* completed;
        Dot kind;
        switch (row.kind)
        {
        case 'R': completed = &progress.resources; kind = Dot::Resource; break;
        case 'B': completed = &progress.bits; kind = Dot::Destructible; break;
        case 'I': completed = &progress.unset; kind = Dot::Destructible; break;
        case 'T':
            if (!showSAMs)
                continue;
            completed = &progress.triggers;
            kind = Dot::SAM;
            break;
        default: continue;
        }
        if (completed->count(row.key))
            continue;
        if (completed != &progress.resources &&
            LiveCompletion(progress.base, progress.liveHead, row.key, completed == &progress.unset))
        {
            ++progress.liveCompleted;
            continue;
        }
        points.push_back({row.x, row.y, kind, opacity, row.centerX, row.centerY, true, mode == ItemMode::Always, row.slot});
    }
    return points;
}
}

void maptools::ConfigureFog(const std::filesystem::path& config)
{
    completionSettings.fog = GetPrivateProfileIntW(L"Map", L"FogOfWar", 1, config.c_str()) != 0;
}

bool maptools::ConfigureFilters(const std::filesystem::path& config)
{
    const bool all = GetPrivateProfileIntW(L"Map", L"AllRemaining", 0, config.c_str()) != 0;
    const auto mode = [&](const wchar_t* key, ItemMode fallback = ItemMode::Completed) {
        if (all)
            return ItemMode::Always;
        const auto value = GetPrivateProfileIntW(L"Map", key, static_cast<int>(fallback), config.c_str());
        return value <= static_cast<unsigned>(ItemMode::Completed) ? static_cast<ItemMode>(value) : fallback;
    };
    const CompletionSettings next{completionSettings.fog,
        all || GetPrivateProfileIntW(L"Map", L"ShowSAMs", 1, config.c_str()) != 0,
        GetPrivateProfileIntW(L"Map", L"ObjectiveMarkers", 1, config.c_str()) != 0,
        mode(L"SettlementTargets", ItemMode::WithSettlementTargets),
        mode(L"FactionItems"), mode(L"OutsideItems"), mode(L"OutsideTargets"), mode(L"BridgeLimbos")};
    const bool changed = next.settlement != completionSettings.settlement ||
        next.faction != completionSettings.faction || next.outside != completionSettings.outside ||
        next.showSAMs != completionSettings.showSAMs || next.objectives != completionSettings.objectives ||
        next.outsideTargets != completionSettings.outsideTargets || next.limbos != completionSettings.limbos;
    completionSettings = next;
    return changed;
}

std::uint64_t maptools::IconKey(float x, float z)
{
    std::uint32_t a, b;
    std::memcpy(&a, &x, sizeof(a));
    std::memcpy(&b, &z, sizeof(b));
    return static_cast<std::uint64_t>(a) << 32 | b;
}

void maptools::PrepareTargets(const std::filesystem::path& game, void (*progress)(float))
{
    targetsCatalog = MakeCatalog(jc2::ReadSettlements(game), jc2::ReadWorldObjects(game, progress));
    catalogReady.store(true);
}

maptools::Targets maptools::Remaining() noexcept
{
    Targets targets;
    try
    {
        if (!catalogReady.load())
            return {};
        const auto& catalog = targetsCatalog.entries;
        Progress progress;
        progress.settlements = targetsCatalog.settlements;
        if (catalog.empty() || !Snapshot(reinterpret_cast<Address>(GetModuleHandleW(nullptr)), completionSettings.fog, completionSettings.showSAMs, progress))
            return {};
        targets.points = Filter(catalog, progress, completionSettings.showSAMs, completionSettings.settlement);
        AddFactionItems(targets.points, progress, completionSettings.faction);
        const auto outside = AddOutside(targets.points, catalog, progress, completionSettings);
        targets.outsideRemaining = outside.items;
        targets.outsideTargets = outside.targets;
        targets.limbosRemaining = outside.limbos;
        if (completionSettings.objectives)
            AddObjectives(targets.points, progress);
        for (const auto& marker : progress.factionMarkers)
        {
            targets.factionItems.push_back({marker.x, marker.y, Dot::Faction, 1.0f, marker.x, marker.y, false});
            const auto* owner = Owner(progress, marker.x, marker.y);
            targets.factionOwners.push_back({marker.x, marker.y, owner ? owner->id : 0, owner ? owner->done : 0u,
                owner ? owner->total : 0u, owner && owner->discovered, owner && owner->completed,
                progress.shownFactionIcons.contains(marker.key)});
        }
        for (const auto& center : progress.centers)
            targets.settlements.push_back({center.id, center.done, center.total, center.discovered, center.completed});
        targets.shownFactionIcons = std::move(progress.shownFactionIcons);
        targets.radarOnlyIcons = std::move(progress.radarOnlyIcons);
        targets.liveCompleted = progress.liveCompleted;
        targets.valid = true;
        return targets;
    }
    catch (...)
    {
        return {};
    }
}

float maptools::Point::DrawOpacity(float zoom) const
{
    if (allZooms || kind == Dot::Objective)
        return opacity;
    const float faded = opacity * zoom;
    return 0.99f * (kind == Dot::Resource ? faded * (1.4f - 0.4f * faded) : faded);
}

void maptools::Point::Center()
{
    x -= 16384.0f;
    y = 16384.0f - y;
    centerX -= 16384.0f;
    centerY = 16384.0f - centerY;
}

void maptools::VisibleMarkers::Select(const std::vector<Point>& candidates, float x, float y, float z, float aspect, bool targets,
    float dots, MarkerStyle style)
{
    points.clear();
    nearest = {};
    cameraX = x;
    cameraY = y;
    cameraZ = z;
    dotOpacity = std::clamp(dots, 0.0f, 1.0f);
    // The map fits 32768 metres vertically at Z=-39800. Keep a margin for the dot radius.
    const float halfHeight = -z * (16384.0f / 39800.0f);
    for (const auto& point : candidates)
    {
        if (point.opacity > 0 && (targets || point.allZooms || point.kind == Dot::Objective) &&
            std::abs(point.x - x) <= halfHeight * aspect + 32 && std::abs(point.y - y) <= halfHeight + 32)
            points.push_back(point);
    }

    if (style == MarkerStyle::Dots)
        return;

    // Compare projected spacing at 1080p. Wide views can contain the entire world.
    const auto fade = [](float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    };
    constexpr float stockLimit = -6000, extendedLimit = -2000;
    const float zoom = fade((z - stockLimit) / (extendedLimit - stockLimit));
    if (style == MarkerStyle::Icons)
    {
        for (auto& point : points)
            point.bubble = point.slot >= 0 ? zoom : 0.0f;
        return;
    }
    if (zoom <= 0)
        return;
    const float units = (depth - z) * (32768.0f / (39800 * 1080));
    const float reach = 36 * units;
    std::vector<Point*> ordered;
    ordered.reserve(points.size());
    for (auto& point : points)
    {
        point.bubble = point.slot >= 0 ? zoom : 0.0f;
        ordered.push_back(&point);
    }
    std::ranges::sort(ordered, {}, &Point::x);
    for (auto a = ordered.begin(); a != ordered.end(); ++a)
        for (auto b = a + 1; b != ordered.end() && (*b)->x - (*a)->x < reach; ++b)
        {
            const float dy = (*b)->y - (*a)->y;
            if (std::abs(dy) >= reach)
                continue;
            const float spacing = std::hypot((*b)->x - (*a)->x, dy) / units;
            const float mix = zoom * fade((spacing - 18) / 18);
            (*a)->bubble = std::min((*a)->bubble, mix);
            (*b)->bubble = std::min((*b)->bubble, mix);
        }
}

const maptools::Point* maptools::VisibleMarkers::Closest(float x, float y, float radius) const
{
    // Follow the view ray from the ground point up to the dot plane, as Precise Hover compares icons by angle.
    const float scale = cameraZ < depth ? (cameraZ - depth) / cameraZ : 1.0f;
    const float planeX = cameraX + (x - cameraX) * scale;
    const float planeY = cameraY + (y - cameraY) * scale;
    const Point* closest = nullptr;
    float limit = radius * scale * radius * scale;
    for (const auto& point : points)
    {
        const float drawn = point.DrawOpacity(dotOpacity);
        if (drawn < minimumOpacity)
            continue;
        const float dx = point.x - planeX;
        const float dy = point.y - planeY;
        const float distance = dx * dx + dy * dy;
        if (distance < limit)
        {
            closest = &point;
            limit = distance;
        }
    }
    return closest;
}

float maptools::VisibleMarkers::Opacity(float iconX, float iconY)
{
    // Allow rounding between the PDA icon coordinates and the catalog center.
    for (const auto& point : points)
    {
        if (!point.settlementTarget)
            continue;
        const float dx = iconX - point.centerX;
        const float dy = iconY - point.centerY;
        const float distanceSquared = dx * dx + dy * dy;
        if (nearest.distanceSquared < 0 || distanceSquared < nearest.distanceSquared)
            nearest = {distanceSquared, iconX, iconY, point.centerX, point.centerY};
        if (distanceSquared <= tolerance * tolerance)
            return std::clamp(point.opacity, 0.0f, 1.0f);
    }
    return 0;
}

float maptools::MapClock::Step(std::int64_t now, std::int64_t frequency)
{
    const auto previous = last;
    last = now;
    if (previous > 0 && now > previous && frequency > 0 && now - previous <= frequency / 10)
        return static_cast<float>(now - previous) / static_cast<float>(frequency);
    return 1.0f / 60.0f;
}
