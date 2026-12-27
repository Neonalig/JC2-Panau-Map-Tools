#include "../src/Completion.cpp"
#include "../src/Radar.h"
#include <cstdio>
#include <string_view>

namespace
{
template<typename T> void Put(Address at, T value)
{
    *reinterpret_cast<T*>(at) = value;
}

bool CheckObjects(Progress& progress)
{
    BYTE storage[32]{}, head[40]{}, node[40]{};
    const auto tree = reinterpret_cast<Address>(storage);
    const auto sentinel = reinterpret_cast<Address>(head);
    const auto entry = reinterpret_cast<Address>(node);
    Put(tree + 4, sentinel);
    Put(tree + 8, 1u);
    Put(sentinel + 4, entry);
    Put(entry, sentinel);
    Put(entry + 8, sentinel);
    Put(entry + 0x10, Key{42});
    if (!ReadTree(tree, false, progress.resources) || progress.resources.count(42) != 1)
        return false;
    if (!ReadTree(tree, true, progress.triggers) || !progress.triggers.empty())
        return false;
    Put(entry + 0x19, BYTE{1});
    Put(entry + 0x10, Key{43});
    if (!ReadTree(tree, true, progress.triggers) || progress.triggers.count(43) != 1)
        return false;
    Put(entry + 8, entry);
    if (ReadTree(tree, true, progress.triggers))
        return false;

    Key data[]{44, 45, UINT64_MAX};
    BYTE bits[]{1};
    Put(tree, reinterpret_cast<Address>(data));
    Put(tree + 4, reinterpret_cast<Address>(bits));
    Put(tree + 8, 3u);
    return ReadBits(tree, progress) && progress.bits.count(44) == 1 && progress.unset.count(45) == 1;
}

bool CheckLiveObjects()
{
    BYTE head[40]{}, node[40]{}, control[16]{}, object[384]{}, methods[192]{}, state[128]{};
    Progress progress;
    progress.reveal[1] = 1;
    progress.liveHead = reinterpret_cast<Address>(head);
    const auto entry = reinterpret_cast<Address>(node);
    const auto instance = reinterpret_cast<Address>(object);
    const auto table = reinterpret_cast<Address>(methods);
    Put(progress.liveHead + 4, entry);
    Put(entry + 0x10, Key{42});
    Put(entry + 0x18, instance);
    Put(entry + 0x1c, reinterpret_cast<Address>(control));
    control[4] = 1;
    Put(instance, table);
    Put(instance + 0x24, Key{42});
    Put(table + 0xac, 0x211d00u);
    const std::vector<Entry> rows{{42, 1, 'B', 0, 0}, {43, 1, 'R', 0, 0}};
    if (Filter(rows, progress).size() != 2)
        return false;
    object[0x30] = 0x20;
    progress.liveCompleted = 0;
    const auto points = Filter(rows, progress);
    if (points.size() != 1 || points[0].kind != Dot::Resource || progress.liveCompleted != 1)
        return false;
    Put(table + 0xac, 0x415400u);
    Put(instance + 0xe4, reinterpret_cast<Address>(state));
    state[0x78] = 1;
    if (!LiveCompletion(0, progress.liveHead, 42, false))
        return false;
    // A loaded SAM site counts as destroyed by its flag or its destroyed FSM state.
    Put(table + 0xac, 0x1ef890u);
    const std::vector<Entry> sams{{42, 1, 'T', 0, 0}};
    progress.liveCompleted = 0;
    if (Filter(sams, progress, true).size() != 1 || LiveCompletion(0, progress.liveHead, 42, false))
        return false;
    object[0x3c] = 1;
    if (!Filter(sams, progress, true).empty() || progress.liveCompleted != 1)
        return false;
    object[0x3c] = 0;
    Put(instance + 0x104, kSAMDestroyedState);
    if (!LiveCompletion(0, progress.liveHead, 42, false))
        return false;
    control[4] = 0;
    return !LiveCompletion(0, progress.liveHead, 42, false);
}

bool CheckFactionItems()
{
    Progress progress;
    constexpr DWORD residential = 176;
    constexpr DWORD neighbor = 177;
    BYTE icon[64]{}, info[16]{};
    const auto row = reinterpret_cast<Address>(icon);
    const auto details = reinterpret_cast<Address>(info);
    Address icons[]{row};
    Address list[]{reinterpret_cast<Address>(icons), reinterpret_cast<Address>(icons + 1)};
    Put(row + 8, details);
    Put(row + 0x10, 4.0f - 16384);
    Put(row + 0x18, 5.0f - 16384);
    Put(row + 0x30, 0x24u);
    Put(details + 4, WORD{8});
    if (!ReadMapIcons(reinterpret_cast<Address>(list), 0, progress) || progress.factionMarkers.size() != 1)
        return false;
    Put(row + 0x30, 0x25u);
    if (!ReadMapIcons(reinterpret_cast<Address>(list), 0, progress) || progress.factionMarkers.size() != 1)
        return false;

    progress.centers = {{neighbor, 30, 40}, {residential, 8, 9}};
    progress.reveal[neighbor] = 0;
    progress.completedSettlements.insert(neighbor);
    const auto markers = [&](ItemMode mode) {
        std::vector<maptools::Point> points;
        AddFactionItems(points, progress, mode);
        return points;
    };
    if (!markers(ItemMode::Completed).empty() || markers(ItemMode::Always).size() != 1)
        return false;
    for (const unsigned done : {5, 49, 50, 51, 75, 100})
    {
        progress.reveal[residential] = Reveal(done, 100, true);
        const std::vector<Entry> targets{{43, residential, 'R', 4, 5, 8, 9}, {44, residential, 'B', 4, 5, 8, 9}};
        const auto faction = markers(ItemMode::WithSettlementTargets);
        const auto normal = Filter(targets, progress);
        if (normal.empty() != faction.empty() ||
            (done <= 50 && !faction.empty()) ||
            (done > 50 && done < 100 && (faction.size() != 1 || normal.size() != 2 ||
                faction[0].opacity != normal[0].opacity || faction[0].opacity != normal[1].opacity)))
            return false;
    }
    progress.reveal[residential] = Reveal(3, 4, true);
    const auto faded = markers(ItemMode::WithSettlementTargets);
    if (!markers(ItemMode::Completed).empty() || markers(ItemMode::Discovered).size() != 1 ||
        faded.size() != 1 || faded[0].opacity != progress.reveal[residential])
        return false;
    progress.reveal[residential] = Reveal(4, 4, true);
    progress.completedSettlements.insert(residential);
    const auto points = markers(ItemMode::Completed);
    if (points.size() != 1 || points[0].kind != Dot::Faction || points[0].opacity != 1 || points[0].x != 4 ||
        !markers(ItemMode::Never).empty() || !markers(ItemMode::WithSettlementTargets).empty())
        return false;
    maptools::VisibleMarkers visible;
    visible.Select(points, 4, 5, -2000, 1);
    return visible.points.size() == 1 && visible.Opacity(8, 9) == 0;
}

bool CheckObjectives()
{
    BYTE objective[64]{}, waypoint[64]{}, hidden[64]{}, listed[64]{}, rim[16]{}, pda[16]{};
    const auto info = reinterpret_cast<Address>(rim);
    Put(info + 4, WORD{40});
    Put(info + 0xC, 0x10u);
    Put(reinterpret_cast<Address>(pda) + 4, WORD{2});
    Put(reinterpret_cast<Address>(pda) + 0xC, 0x14u);
    const auto place = [](BYTE* icon, Address details, float x, float z, DWORD flags) {
        const auto row = reinterpret_cast<Address>(icon);
        Put(row + 8, details);
        Put(row + 0x10, x - 16384);
        Put(row + 0x18, z - 16384);
        Put(row + 0x30, flags);
        return row;
    };
    Address icons[]{place(objective, info, 100, 200, 0x24), place(waypoint, info, 300, 400, 0x24),
        place(hidden, info, 500, 600, 0x20), place(listed, reinterpret_cast<Address>(pda), 700, 800, 0x24)};
    Address list[]{reinterpret_cast<Address>(icons), reinterpret_cast<Address>(icons + 4)};
    Progress progress;
    if (!ReadMapIcons(reinterpret_cast<Address>(list), icons[1], progress) || progress.objectiveMarkers.size() != 1 ||
        progress.objectiveMarkers[0].x != 100 || progress.objectiveMarkers[0].y != 200 || !progress.factionMarkers.empty() ||
        progress.radarOnlyIcons != std::vector<maptools::IconGroup>{{40, 0x24, 0x10, 1}})
        return false;

    std::vector<maptools::Point> points;
    AddObjectives(points, progress);
    if (points.size() != 1 || points[0].kind != Dot::Objective || points[0].opacity != 1 || points[0].settlementTarget)
        return false;
    // Objectives stay at wide zoom.
    std::vector<maptools::Point> candidates(6500, {0, 0, Dot::Resource, 1, 0, 0});
    candidates.push_back({100, 200, Dot::Objective, 1, 100, 200, false});
    maptools::VisibleMarkers visible;
    visible.Select(candidates, 0, 0, -39800, 1);
    if (visible.points.size() != 6501 || std::ranges::count(visible.points, Dot::Objective, &maptools::Point::kind) != 1)
        return false;
    visible.Select(candidates, 0, 0, -39800, 1, false);
    if (visible.points.size() != 1 || visible.points[0].kind != Dot::Objective || visible.Opacity(100, 200) != 0)
        return false;

    BYTE widget[0x210]{}, parent[0x60]{};
    const auto ptr = reinterpret_cast<Address>(widget);
    Put(ptr + 0x70, reinterpret_cast<Address>(parent));
    parent[0x5c] = 2;
    widget[0x94] = 255;
    widget[0x98] = 2;
    Put(ptr + 0x50, 0.75f);
    Put(ptr + 0x54, 0.5f);
    Put(ptr + 0x60, 0.125f);
    Put(ptr + 0x64, 0.25f);
    Put(ptr + 0xd4, 0.125f);
    Put(ptr + 0xd8, 0.5f);
    Put(ptr + 0xe4, 3584.f);
    Put(ptr + 0x128, -15000.f);
    Put(ptr + 0x130, 2000.f);
    Put(ptr + 0x160, 0.5f);
    maptools::Radar view;
    static maptools::Radar::Pixels pixels;
    return view.Read(widget) && view.Paint({{1384, 18384, Dot::Objective, 1}}, pixels) == 0;
}

bool CheckOutsideItems()
{
    constexpr DWORD nearby = 5;
    constexpr DWORD distant = 6;
    Progress progress;
    progress.centers = {{nearby, 10, 10}, {distant, 900, 900}};
    const std::vector<Entry> rows{{1, 0, 'O', 20, 20, 20, 20}, {2, 0, 'O', 880, 880, 880, 880},
        {3, nearby, 'R', 12, 12, 10, 10}};
    const auto add = [&](ItemMode mode) {
        std::vector<maptools::Point> points;
        CompletionSettings settings;
        settings.outside = mode;
        const auto remaining = AddOutside(points, rows, progress, settings).items;
        return std::pair{points, remaining};
    };
    // Undiscovered settlements hide their outside pickups except with Always.
    if (!add(ItemMode::Discovered).first.empty() || add(ItemMode::Always).first.size() != 2 ||
        add(ItemMode::Always).second != 2 || !add(ItemMode::Never).first.empty() || add(ItemMode::Never).second != 2)
        return false;
    progress.reveal[nearby] = Reveal(3, 4, true);
    auto [points, remaining] = add(ItemMode::Discovered);
    if (points.size() != 1 || points[0].x != 20 || points[0].kind != Dot::Resource || points[0].opacity != 1 ||
        points[0].settlementTarget || remaining != 2)
        return false;
    if (add(ItemMode::WithSettlementTargets).first[0].opacity != progress.reveal[nearby] ||
        !add(ItemMode::Completed).first.empty())
        return false;
    progress.completedSettlements.insert(nearby);
    if (add(ItemMode::Completed).first.size() != 1)
        return false;
    progress.resources.insert(1);
    if (!add(ItemMode::Completed).first.empty() || add(ItemMode::Always).second != 1)
        return false;
    // Outside pickups never fade the settlement icon nearest to them.
    maptools::VisibleMarkers visible;
    visible.Select({{10, 10, Dot::Resource, 1, 10, 10, false}}, 0, 0, -3400, 1);
    return visible.points.size() == 1 && visible.Opacity(10, 10) == 0;
}

bool CheckOutsideTargets()
{
    constexpr DWORD nearby = 5;
    Progress progress;
    progress.centers = {{nearby, 10, 10}};
    progress.reveal[nearby] = 0;
    progress.completedSettlements.insert(nearby);
    const std::vector<Entry> rows{{1, 0, 'X', 20, 20, 20, 20}, {2, 0, 'Y', 21, 21, 21, 21},
        {3, 0, 'S', 22, 22, 22, 22}, {4, 0, 'L', 23, 23, 23, 23}};
    CompletionSettings settings;
    settings.outside = ItemMode::Never;
    std::vector<maptools::Point> points;
    auto remaining = AddOutside(points, rows, progress, settings);
    if (points.size() != 4 || remaining.targets != 3 || remaining.limbos != 1 || remaining.items ||
        points[0].kind != Dot::Destructible || points[1].kind != Dot::Destructible || points[2].kind != Dot::SAM ||
        points[3].kind != Dot::Limbo || std::ranges::any_of(points, &maptools::Point::settlementTarget))
        return false;
    // Destroyed targets leave by their save records. Inverted bits clear once done.
    progress.bits.insert(1);
    progress.triggers.insert(3);
    progress.unset.insert(4);
    settings.showSAMs = false;
    points.clear();
    remaining = AddOutside(points, rows, progress, settings);
    if (points.size() != 1 || points[0].x != 21 || remaining.targets != 1 || remaining.limbos)
        return false;
    settings.outsideTargets = ItemMode::Never;
    points.clear();
    remaining = AddOutside(points, rows, progress, settings);
    return points.empty() && remaining.targets == 1;
}

bool CheckAllRemaining()
{
    Progress progress;
    const std::vector<Entry> rows{{1, 0, 'R', 0, 0}, {2, 0, 'B', 1, 2}, {3, 0, 'T', 2, 3}};
    if (!Filter(rows, progress, true, ItemMode::Discovered).empty())
        return false;
    auto points = Filter(rows, progress, true, ItemMode::Always);
    maptools::VisibleMarkers visible;
    visible.Select(points, 0, 0, -39800, 1, false, 0);
    if (visible.points.size() != 3 || !visible.Closest(0, 0, 1) || points.front().DrawOpacity(0) != 1)
        return false;
    progress.resources.insert(1);
    progress.bits.insert(2);
    progress.reveal[0] = 0;
    if (Filter(rows, progress, true, ItemMode::Always).size() != 1 ||
        Filter(rows, progress, true, ItemMode::Discovered).size() != 1 ||
        !Filter(rows, progress, true, ItemMode::Completed).empty())
        return false;
    progress.completedSettlements.insert(0);
    if (Filter(rows, progress, true, ItemMode::Completed).size() != 1)
        return false;
    progress.triggers.insert(3);
    return Filter(rows, progress, true, ItemMode::Always).empty();
}

bool CheckMarkerStyles()
{
    using maptools::MarkerStyle;
    maptools::VisibleMarkers view;
    std::vector<maptools::Point> pair{{0, 0, Dot::Resource, 1, 0, 0, true, true, 25},
        {100, 0, Dot::Destructible, 1, 0, 0, true, true, 13}};
    view.Select(pair, 0, 0, -2000, 1);
    if (view.points.size() != 2 || view.points[0].bubble != 1 || view.points[1].bubble != 1)
        return false;
    view.Select(pair, 0, 0, -2000, 1, true, 1, MarkerStyle::Dots);
    if (view.points.front().bubble != 0)
        return false;
    pair[1].x = 40;
    view.Select(pair, 0, 0, -2000, 1);
    if (!(view.points[0].bubble > 0 && view.points[0].bubble < 1 && view.points[0].bubble == view.points[1].bubble))
        return false;
    pair[1].x = 10;
    view.Select(pair, 0, 0, -2000, 1);
    if (view.points.front().bubble != 0)
        return false;
    pair[1].x = 300;
    for (auto style : {MarkerStyle::Adaptive, MarkerStyle::Icons})
    {
        for (float z : {-8000.f, -6000.f, -4000.f, -2000.f})
        {
            view.Select(pair, 0, 0, z, 1, true, 1, style);
            const float expected = z <= -6000 ? 0.f : z == -4000 ? 0.5f : 1.f;
            if (view.points.size() != 2 || view.points[0].bubble != expected || view.points[1].bubble != expected)
                return false;
        }
    }
    pair[1].slot = -1;
    view.Select(pair, 0, 0, -2000, 1, false, 0, MarkerStyle::Icons);
    if (view.points[0].bubble != 1 || view.points[1].bubble != 0)
        return false;
    pair[1].x = 1500;
    view.Select(pair, 0, 0, -39800, 1, false, 0);
    return view.points.front().bubble == 0;
}

bool CheckSnapping()
{
    // At Z -2000 a dot 1000 units right of the camera is drawn over ground 1027.8 units right.
    const std::vector<maptools::Point> points{{1000, 0, Dot::Resource, 1, 0, 0}, {1020, 0, Dot::Destructible, 1, 0, 0},
        {0, 30, Dot::Destructible, 0.2f, 0, 0}, {0, 200, Dot::Objective, 1, 0, 0, false}};
    maptools::VisibleMarkers visible;
    visible.Select(points, 0, 0, -2000, 2);
    const auto* hit = visible.Closest(1027.8f, 0, 15);
    if (!hit || hit->x != 1000 || !(hit = visible.Closest(1048, 0, 15)) || hit->x != 1020)
        return false;
    // Faint dots cannot be selected. The settlement dot fade applies to targets only.
    if (visible.Closest(0, 30, 15) || !(hit = visible.Closest(0, 205, 15)) || hit->kind != Dot::Objective)
        return false;
    visible.Select(points, 0, 0, -2000, 2, true, 0.15f);
    return !visible.Closest(1027.8f, 0, 15) && visible.Closest(0, 205, 15);
}

bool CheckSettlementFilter()
{
    BYTE icon[256]{}, stray[256]{}, handler[64]{}, owners[80]{};
    const auto table = reinterpret_cast<Address>(handler);
    Address list[]{reinterpret_cast<Address>(icon), reinterpret_cast<Address>(stray)};
    Put(table, reinterpret_cast<Address>(list));
    Put(table + 4, reinterpret_cast<Address>(list + 2));
    Put(table + 0x14, 3u);
    Put(table + 0x18, reinterpret_cast<Address>(owners));
    Put(reinterpret_cast<Address>(icon) + 0x54, 1u);
    Put(reinterpret_cast<Address>(stray) + 0x54, 2u);
    Progress progress;
    progress.settlements = {1};
    return ReadSettlements(table, table, false, true, progress) && progress.centers.size() == 1 &&
        progress.centers[0].id == 1;
}

bool CheckMarkerOwners()
{
    maptools::Point point{16384, 16384, Dot::Resource, 0.75f, 16234, 16484};
    point.Center();
    if (point.x != 0 || point.y != 0 || point.centerX != -150 || point.centerY != -100)
        return false;

    maptools::VisibleMarkers visible;
    visible.Select({point, {0, 0, Dot::Destructible, 0, 0, 0}, {4000, 0, Dot::Resource, 1, 300, 0}}, 0, 0, -3400, 1);
    if (visible.points.size() != 1 || visible.Opacity(0, 0) || visible.Opacity(300, 0) ||
        visible.Opacity(-150, -67) || visible.nearest.distanceSquared != 33 * 33)
        return false;
    if (visible.Opacity(-150, -68) != 0.75f || visible.Opacity(-150, -100) != 0.75f)
        return false;

    std::vector<maptools::Point> candidates(128, point);
    candidates.push_back({1000, 0, Dot::Destructible, 1, 700, 0});
    visible.Select(candidates, 0, 0, -3400, 1);
    if (visible.points.size() != 129 || visible.Opacity(700, 0) != 1 || visible.Opacity(-150, -100) != 0.75f)
        return false;
    visible.Select(candidates, 1000, 0, -3400, 1);
    return visible.Opacity(700, 0) == 1 && visible.nearest.distanceSquared == 0;
}

bool CheckClock()
{
    maptools::MapClock clock;
    constexpr float fallback = 1.0f / 60;
    return clock.Step(1000, 1000) == fallback && clock.Step(1005, 1000) == 0.005f &&
        clock.Step(1105, 1000) == 0.1f && clock.Step(1206, 1000) == fallback &&
        clock.Step(1206, 1000) == fallback && clock.Step(1210, 0) == fallback;
}

bool CheckRadar(const char* game)
{
    if (game && *game)
    {
        if (!maptools::LoadRadarSprite(game))
            return false;
        const auto* mask = maptools::RadarMask();
        if (!mask || (*mask)[0] || (*mask)[15 * 32 + 15] != 255 || (*mask)[16 * 32 + 16] != 253)
            return false;
    }
    BYTE widget[0x210]{}, parent[0x60]{};
    const auto ptr = reinterpret_cast<Address>(widget);
    Put(ptr + 0x70, reinterpret_cast<Address>(parent));
    widget[0x94] = 255;
    widget[0x98] = 2;
    Put(ptr + 0x50, 0.75f);
    Put(ptr + 0x54, 0.5f);
    Put(ptr + 0x60, 0.125f);
    Put(ptr + 0x64, 0.25f);
    Put(ptr + 0xd4, 0.125f);
    Put(ptr + 0xd8, 0.5f);
    Put(ptr + 0xe4, 3584.f);
    Put(ptr + 0x128, -15000.f);
    Put(ptr + 0x130, 2000.f);
    Put(ptr + 0x160, 0.5f);
    maptools::Radar view;
    if (view.Read(widget))
        return false;
    parent[0x5c] = 2;
    jc2::Placement rect{};
    if (!view.Read(widget) || view.range != 896 || !view.Place(2160, 1080, rect) ||
        rect.x != 1620 || rect.y != 540 || rect.width != 270 || rect.height != 270)
        return false;
    static maptools::Radar::Pixels pixels;
    const std::vector<maptools::Point> points{
        {1832, 18384, Dot::Limbo, 1}, {1384, 18384, Dot::Faction, 1}, {1384, 17936, Dot::Resource, 0.5f},
        {1384, 19280, Dot::Destructible, 1}, {1384, 18384, Dot::SAM, 0}};
    if (view.Paint(points, pixels) != 2 || pixels[128 * 256 + 192] != 0xff3080ff ||
        pixels[64 * 256 + 128] != 0x80088020 || pixels[128 * 256 + 128])
        return false;
    if (maptools::RadarMask() && (!(pixels[128 * 256 + 197] >> 24) || pixels[128 * 256 + 201]))
        return false;
    if (game && *game)
    {
        using maptools::MarkerStyle;
        static maptools::Radar::Pixels icons, dots;
        for (int slot : {10, 13, 23, 24, 25, 26})
        {
            const maptools::Point target{1832, 18384, Dot::Resource, 1, 0, 0, false, true, slot};
            if (!maptools::RadarIcon(slot) || view.Paint({target}, dots, MarkerStyle::Dots) != 1 ||
                view.Paint({target}, icons, MarkerStyle::Icons) != 1 || dots == icons ||
                view.Paint({target}, pixels) != 1 || pixels != icons ||
                std::ranges::count_if(icons, [](auto pixel) { return pixel >> 24; }) <= 400)
                return false;
            auto native = target;
            native.kind = Dot::Faction;
            native.x += 84;
            if (view.Paint({target, native}, pixels) != 1 || pixels != dots)
                return false;
        }
    }
    Put(ptr + 0x158, 0.5f);
    Put(ptr + 0x160, 0.f);
    Put(ptr + 0xd8, 0.25f);
    widget[0x94] = 128;
    if (!view.Read(widget) || view.range != 1792 || view.Paint(points, pixels) != 3 ||
        pixels[128 * 256 + 192] || pixels[160 * 256 + 128] != 0x80184080 ||
        pixels[128 * 256 + 160] != 0x40044010 || pixels[128 * 256 + 64] != 0x80801919)
        return false;
    widget[0x94] = 0;
    if (view.Read(widget))
        return false;
    widget[0x94] = 255;
    Put(ptr + 0x158, 0.f);
    if (view.Read(widget))
        return false;
    Put(ptr + 0x158, 1.f);
    Put(ptr + 0x50, 0.95f);
    return !view.Read(widget);
}

bool CheckSettlements(Progress& progress)
{
    BYTE icon[256]{}, handler[64]{}, owners[80]{}, info[64]{};
    const auto row = reinterpret_cast<Address>(icon);
    const auto table = reinterpret_cast<Address>(handler);
    Address list[]{row};
    Put(table, reinterpret_cast<Address>(list));
    Put(table + 4, reinterpret_cast<Address>(list + 1));
    Put(table + 0x14, 2u);
    Put(table + 0x18, reinterpret_cast<Address>(owners));
    Put(row + 0x54, 1u);
    Put(row + 0x62, WORD{6});
    Put(row + 0x60, WORD{7});
    if (!ReadSettlements(table, table, false, true, progress) || !progress.reveal.empty())
        return false;
    owners[48] = 1;
    if (!ReadSettlements(table, table, false, true, progress) || progress.reveal[1] != 1)
        return false;
    Put(row + 8, reinterpret_cast<Address>(info));
    Put(reinterpret_cast<Address>(info) + 4, WORD{32});
    Put(row + 0x20, 99u);
    Put(row + 0x30, 0x24u);
    if (!ReadSettlements(table, table, true, true, progress) || progress.reveal[99] != 1 ||
        !progress.completedSettlements.empty())
        return false;
    // A full count without the PDA checkmark is not complete.
    Put(row + 0x62, WORD{7});
    Progress counted;
    if (!ReadSettlements(table, table, false, true, counted) || counted.reveal[1] != 0 ||
        !counted.completedSettlements.empty())
        return false;
    Put(row + 0x30, 0x34u);
    Progress completed;
    return ReadSettlements(table, table, false, true, completed) &&
        completed.reveal[1] == 0 && completed.completedSettlements.contains(1);
}

bool CheckClaimedBase()
{
    // A claimed base keeps optional targets such as SAM sites, which the game leaves out of its count.
    BYTE icon[256]{}, handler[64]{}, owners[80]{}, marker[64]{}, info[16]{};
    const auto base = reinterpret_cast<Address>(icon);
    const auto table = reinterpret_cast<Address>(handler);
    Address list[]{base};
    Put(table, reinterpret_cast<Address>(list));
    Put(table + 4, reinterpret_cast<Address>(list + 1));
    Put(table + 0x14, 2u);
    Put(table + 0x18, reinterpret_cast<Address>(owners));
    owners[48] = 1;
    Put(base + 0x54, 1u);
    Put(base + 0x10, 100.0f - 16384);
    Put(base + 0x18, 100.0f - 16384);
    Put(base + 0x30, 0x34u);
    Put(base + 0x60, WORD{23});
    Put(base + 0x62, WORD{21});
    Progress progress;
    if (!ReadSettlements(table, table, false, true, progress) || !progress.completedSettlements.contains(1) ||
        !progress.centers[0].completed || progress.centers[0].done != 21)
        return false;

    const auto skull = reinterpret_cast<Address>(marker);
    Address icons[]{skull};
    Address skulls[]{reinterpret_cast<Address>(icons), reinterpret_cast<Address>(icons + 1)};
    Put(skull + 8, reinterpret_cast<Address>(info));
    Put(skull + 0x10, 300.0f - 16384);
    Put(skull + 0x18, 100.0f - 16384);
    Put(skull + 0x30, 0x24u);
    Put(reinterpret_cast<Address>(info) + 4, WORD{10});
    std::vector<maptools::Point> points;
    if (!ReadMapIcons(reinterpret_cast<Address>(skulls), 0, progress))
        return false;
    AddFactionItems(points, progress, ItemMode::Completed);
    const std::vector<Entry> sam{{9, 0, 'S', 120, 100, 120, 100}};
    CompletionSettings settings;
    AddOutside(points, sam, progress, settings);
    return points.size() == 2 && points[0].kind == Dot::Faction && points[1].kind == Dot::SAM && points[1].opacity == 1;
}
}

bool CheckCatalog(const std::filesystem::path& game)
{
    const auto catalog = MakeCatalog(jc2::ReadSettlements(game),
        jc2::ReadWorldObjects(game, std::filesystem::absolute("test-cache/world-objects.bin"), nullptr));
    const auto count = [&](char kind) { return std::ranges::count(catalog.entries, kind, &Entry::kind); };
    if (catalog.entries.size() != 6252 || catalog.settlements.size() != 369 || !catalog.settlements.contains(0) ||
        count('R') != 2181 || count('O') != 343 || count('B') != 2951 || count('I') != 49 || count('T') != 183 ||
        count('X') != 367 || count('Y') != 1 || count('S') != 2 || count('L') != 175)
        return false;
    const auto badges = [&](int slot) { return std::ranges::count(catalog.entries, slot, &Entry::slot); };
    if (badges(25) != 400 || badges(26) != 862 || badges(24) != 812 || badges(23) != 450 ||
        badges(10) != 50 || badges(13) != 3318 || badges(-1) != 360)
        return false;
    Keys unique;
    for (const auto& row : catalog.entries)
    {
        const auto oid = static_cast<DWORD>(row.key);
        if (!unique.insert(row.key).second || oid == 0xFF07CBB3u ||
            (row.kind == 'R' || row.kind == 'O') != (oid == 0x938A3A26u))
            return false;
        if (std::string_view("OXYSL").find(row.kind) != std::string_view::npos &&
            (row.settlement || row.x != row.centerX || row.y != row.centerY))
            return false;
    }
    return true;
}

int main(int argc, char** argv)
{
    const auto sample = MakeCatalog({{"test", "", "", 0, 30, 1, 0, 40, -10}},
        {{1, 2, -12, 14, 0, 'R'}, {3, 4, -15, 10, 0, 'O'}});
    if (sample.entries[0].key != 0x100000002ull || sample.entries[0].x != 16372 || sample.entries[0].y != 16398 ||
        sample.entries[0].centerX != 16424 || sample.entries[0].centerY != 16374 ||
        sample.entries[1].centerX != 16369 || sample.entries[1].centerY != 16394 || maptools::Remaining().valid)
        return 1;
    if (argc > 1 && *argv[1] && !CheckCatalog(argv[1]))
        return 1;
    if (!CheckFactionItems() || !CheckOutsideItems() || !CheckOutsideTargets() ||
        !CheckSettlementFilter() || !CheckClaimedBase())
        return 6;
    if (Reveal(0, 4, true) != 0 || Reveal(2, 4, true) != 0 || Reveal(3, 4, true) < 0.7f ||
        Reveal(4, 4, true) != 0 || Reveal(9, 10, true) != 1 || Reveal(0, 4, false) != 1 || Reveal(4, 4, false) != 0)
        return 2;
    Progress progress;
    if (!CheckObjects(progress) || !CheckSettlements(progress) || !CheckLiveObjects())
        return 3;
    const std::vector<Entry> sams{{43, 1, 'T', 0, 0}, {51, 1, 'T', 1, 2}};
    const auto enabled = Filter(sams, progress, true);
    if (!Filter(sams, progress).empty() || enabled.size() != 1 || enabled[0].kind != Dot::SAM || enabled[0].x != 1)
        return 6;
    const auto filtered = Filter({{42, 1, 'R', 0, 0}, {43, 1, 'T', 0, 0}, {44, 1, 'B', 0, 0},
        {45, 1, 'I', 0, 0}, {99, 1, 'R', 11, 12, 80, 160}, {222, 3, 'R', 30, 80}, {777, 99, 'T', 19, 20}}, progress, true);
    if (filtered.size() != 2 || filtered[0].kind != Dot::Resource || filtered[0].x != 11 || filtered[1].kind != Dot::SAM ||
        filtered[0].centerX != 80 || filtered[0].centerY != 160)
        return 4;
    if (!CheckMarkerOwners() || !CheckClock() || !CheckSnapping() || !CheckAllRemaining() || !CheckMarkerStyles())
        return 5;
    if (!CheckRadar(argc > 1 ? argv[1] : ""))
        return 7;
    if (!CheckObjectives())
        return 8;
    std::puts("Checked settlement discovery, completion, save records, outside pickups and targets, objectives, "
        "marker ownership, snapping, radar and map timing.");
    return 0;
}
