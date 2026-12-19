#include "Completion.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>

namespace
{
using Key = std::uint64_t;
using Address = std::uintptr_t;
using Keys = std::unordered_set<Key>;
using maptools::Dot;
enum class FactionItems { Never, Discovered, Always, WithSettlementTargets, Completed };
struct CompletionSettings {
    bool fog = true, showSAMs = true;
    FactionItems faction = FactionItems::Completed;
} completionSettings;
constexpr size_t kCatalogSize = 5364;

struct Entry
{
    Key key;
    DWORD settlement;
    char kind;
    float x, y, centerX, centerY;
};

struct Progress
{
    struct Center { DWORD id; float x, y; };
    struct FactionMarker { float x, y; std::uint64_t key; };
    Keys resources, triggers, bits, unset;
    Address base{}, liveHead{};
    unsigned liveCompleted{};
    std::unordered_map<DWORD, float> reveal;
    std::unordered_set<DWORD> completedSettlements;
    std::vector<Center> centers;
    std::vector<FactionMarker> factionMarkers;
    std::unordered_set<std::uint64_t> shownFactionIcons;
};

std::vector<Entry> LoadCatalog(const std::filesystem::path& file)
{
    std::ifstream input(file);
    std::vector<Entry> entries;
    Entry row{};
    char a, b, c, d, e, f;
    while (input >> std::hex >> row.key >> a >> row.settlement >> b >> row.kind >> c >> row.x >> d >> row.y
                 >> e >> row.centerX >> f >> row.centerY)
    {
        if (a != ',' || b != ',' || c != ',' || d != ',' || e != ',' || f != ',' || entries.size() >= kCatalogSize ||
            !(row.x >= 0 && row.x <= 32768 && row.y >= 0 && row.y <= 32768 &&
              row.centerX >= 0 && row.centerX <= 32768 && row.centerY >= 0 && row.centerY <= 32768))
            return {};
        entries.push_back(row);
    }
    if (entries.size() != kCatalogSize || !input.eof())
        return {};
    return entries;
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
        progress.centers.push_back({id, Read<float>(icon + 0x10) + 16384, Read<float>(icon + 0x18) + 16384});
        if (!discovered)
            continue;
        const auto done = Read<WORD>(icon + 0x62);
        const auto total = Read<WORD>(icon + 0x60);
        progress.reveal[id] = Reveal(done, total, fog);
        if (total && done >= total)
            progress.completedSettlements.insert(id);
    }
    return true;
}

bool ReadFactionIcons(Address icons, Progress& progress)
{
    const auto start = Read<Address>(icons);
    const auto end = Read<Address>(icons + 4);
    if (end < start || end - start > 4096 * sizeof(Address) || (end - start) % sizeof(Address))
        return false;
    for (auto slot = start; slot < end; slot += sizeof(Address))
    {
        const auto icon = Read<Address>(slot);
        const auto info = icon ? Read<Address>(icon + 8) : 0;
        if (!info)
            continue;
        // GetIconInfo maps game icon kinds 8 through 10 to the faction marker.
        const auto type = Read<WORD>(info + 4);
        const auto flags = Read<DWORD>(icon + 0x30);
        if (type < 8 || type > 10 || (flags & 0x25) != 0x24 || (Read<DWORD>(info + 0xC) & 4))
            continue;
        const auto x = Read<float>(icon + 0x10);
        const auto z = Read<float>(icon + 0x18);
        progress.factionMarkers.push_back({x + 16384, z + 16384, maptools::IconKey(x, z)});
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
        return save && map && handler &&
            ReadSettlements(map + 0x38, handler, false, fog, progress) &&
            ReadSettlements(map + 0x28, handler, true, fog, progress) &&
            ReadFactionIcons(map + 0x38, progress) && ReadFactionIcons(map + 0x28, progress) &&
            ReadFactionIcons(map + 0x48, progress) &&
            ReadTree(save + 0x228, false, progress.resources) &&
            (!showSAMs || ReadTree(save + 0x698 + 0x24, true, progress.triggers)) &&
            ReadBits(save + 0x30, progress);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

void AddFactionItems(std::vector<maptools::Point>& points, Progress& progress, FactionItems mode)
{
    if (mode == FactionItems::Never)
        return;
    for (const auto& marker : progress.factionMarkers)
    {
        if (mode == FactionItems::Always)
        {
            points.push_back({marker.x, marker.y, Dot::Faction, 1.0f, marker.x, marker.y});
            progress.shownFactionIcons.insert(marker.key);
            continue;
        }
        const auto distance = [&](const Progress::Center& center) {
            const float dx = center.x - marker.x;
            const float dy = center.y - marker.y;
            return dx * dx + dy * dy;
        };
        const auto owner = std::ranges::min_element(progress.centers, {}, distance);
        if (owner == progress.centers.end())
            continue;
        const auto reveal = progress.reveal.find(owner->id);
        if (reveal == progress.reveal.end())
            continue;
        const float opacity = mode == FactionItems::Discovered ? 1.0f :
            mode == FactionItems::Completed ? (progress.completedSettlements.contains(owner->id) ? 1.0f : 0.0f) :
            reveal->second;
        if (opacity > 0.0f)
        {
            points.push_back({marker.x, marker.y, Dot::Faction, opacity, owner->x, owner->y});
            progress.shownFactionIcons.insert(marker.key);
        }
    }
}

std::vector<maptools::Point> Filter(const std::vector<Entry>& catalog, Progress& progress, bool showSAMs = false)
{
    std::vector<maptools::Point> points;
    for (const auto& row : catalog)
    {
        const auto found = progress.reveal.find(row.settlement);
        if (found == progress.reveal.end() || found->second <= 0)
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
        if ((completed == &progress.bits || completed == &progress.unset) &&
            LiveCompletion(progress.base, progress.liveHead, row.key, completed == &progress.unset))
        {
            ++progress.liveCompleted;
            continue;
        }
        points.push_back({row.x, row.y, kind, found->second, row.centerX, row.centerY});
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
    const auto mode = GetPrivateProfileIntW(L"Map", L"FactionItems", static_cast<int>(FactionItems::Completed), config.c_str());
    const auto faction = mode <= static_cast<unsigned>(FactionItems::Completed) ? static_cast<FactionItems>(mode) : FactionItems::Completed;
    const bool showSAMs = GetPrivateProfileIntW(L"Map", L"ShowSAMs", 1, config.c_str()) != 0;
    const bool changed = faction != completionSettings.faction || showSAMs != completionSettings.showSAMs;
    completionSettings.faction = faction;
    completionSettings.showSAMs = showSAMs;
    return changed;
}

std::uint64_t maptools::IconKey(float x, float z)
{
    std::uint32_t a, b;
    std::memcpy(&a, &x, sizeof(a));
    std::memcpy(&b, &z, sizeof(b));
    return static_cast<std::uint64_t>(a) << 32 | b;
}

maptools::Targets maptools::Remaining() noexcept
{
    Targets targets;
    try
    {
        wchar_t path[MAX_PATH];
        const auto length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return {};
        const auto game = std::filesystem::path(path).parent_path();
        static const auto catalog = LoadCatalog(game / L"JC2PanauMapTools" / L"settlements.csv");
        Progress progress;
        if (catalog.empty() || !Snapshot(reinterpret_cast<Address>(GetModuleHandleW(nullptr)), completionSettings.fog, completionSettings.showSAMs, progress))
            return {};
        targets.points = Filter(catalog, progress, completionSettings.showSAMs);
        AddFactionItems(targets.points, progress, completionSettings.faction);
        for (const auto& marker : progress.factionMarkers)
            targets.factionItems.push_back({marker.x, marker.y, Dot::Faction, 1.0f, marker.x, marker.y});
        targets.shownFactionIcons = std::move(progress.shownFactionIcons);
        targets.liveCompleted = progress.liveCompleted;
        targets.valid = true;
        return targets;
    }
    catch (...)
    {
        return {};
    }
}

void maptools::Point::Center()
{
    x -= 16384.0f;
    y = 16384.0f - y;
    centerX -= 16384.0f;
    centerY = 16384.0f - centerY;
}

void maptools::VisibleMarkers::Select(const std::vector<Point>& candidates, float x, float y, float z, float aspect)
{
    constexpr size_t maxDots = 128;
    points.clear();
    nearest = {};
    // The map fits 32768 metres vertically at Z=-39800. Keep a margin for the dot radius.
    const float halfHeight = -z * (16384.0f / 39800.0f);
    for (const auto& point : candidates)
    {
        if (point.opacity > 0 && std::abs(point.x - x) <= halfHeight * aspect + 32 &&
            std::abs(point.y - y) <= halfHeight + 32)
            points.push_back(point);
    }
    if (points.size() > maxDots)
    {
        const auto distance = [x, y](const Point& p) {
            return (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
        };
        std::nth_element(points.begin(), points.begin() + maxDots, points.end(),
            [&](const auto& a, const auto& b) { return distance(a) < distance(b); });
        points.resize(maxDots);
    }
}

const maptools::Point* maptools::VisibleMarkers::Closest(float x, float y, float radius) const
{
    const Point* closest = nullptr;
    float limit = radius * radius;
    for (const auto& point : points)
    {
        const float dx = point.x - x;
        const float dy = point.y - y;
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
        if (point.kind == Dot::Faction)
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
