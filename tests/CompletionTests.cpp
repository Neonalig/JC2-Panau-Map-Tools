#include "../src/Completion.cpp"
#include "../src/Radar.h"
#include <cstdio>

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
    if (!ReadFactionIcons(reinterpret_cast<Address>(list), progress) || progress.factionMarkers.size() != 1)
        return false;
    Put(row + 0x30, 0x25u);
    if (!ReadFactionIcons(reinterpret_cast<Address>(list), progress) || progress.factionMarkers.size() != 1)
        return false;

    progress.centers = {{neighbor, 30, 40}, {residential, 8, 9}};
    progress.reveal[neighbor] = 0;
    progress.completedSettlements.insert(neighbor);
    const auto markers = [&](FactionItems mode) {
        std::vector<maptools::Point> points;
        AddFactionItems(points, progress, mode);
        return points;
    };
    if (!markers(FactionItems::Completed).empty() || markers(FactionItems::Always).size() != 1)
        return false;
    for (const unsigned done : {5, 49, 50, 51, 75, 100})
    {
        progress.reveal[residential] = Reveal(done, 100, true);
        const std::vector<Entry> targets{{43, residential, 'R', 4, 5, 8, 9}, {44, residential, 'B', 4, 5, 8, 9}};
        const auto faction = markers(FactionItems::WithSettlementTargets);
        const auto normal = Filter(targets, progress);
        if (normal.empty() != faction.empty() ||
            (done <= 50 && !faction.empty()) ||
            (done > 50 && done < 100 && (faction.size() != 1 || normal.size() != 2 ||
                faction[0].opacity != normal[0].opacity || faction[0].opacity != normal[1].opacity)))
            return false;
    }
    progress.reveal[residential] = Reveal(3, 4, true);
    const auto faded = markers(FactionItems::WithSettlementTargets);
    if (!markers(FactionItems::Completed).empty() || markers(FactionItems::Discovered).size() != 1 ||
        faded.size() != 1 || faded[0].opacity != progress.reveal[residential])
        return false;
    progress.reveal[residential] = Reveal(4, 4, true);
    progress.completedSettlements.insert(residential);
    const auto points = markers(FactionItems::Completed);
    if (points.size() != 1 || points[0].kind != Dot::Faction || points[0].opacity != 1 || points[0].x != 4 ||
        !markers(FactionItems::Never).empty() || !markers(FactionItems::WithSettlementTargets).empty())
        return false;
    maptools::VisibleMarkers visible;
    visible.Select(points, 4, 5, -2000, 1);
    return visible.points.size() == 1 && visible.Opacity(8, 9) == 0;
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
    if (visible.points.size() != 128 || visible.Opacity(700, 0) || visible.Opacity(-150, -100) != 0.75f)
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

bool CheckRadar()
{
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
        {1832, 18384, Dot::Faction, 1}, {1384, 17936, Dot::Resource, 0.5f},
        {1384, 19280, Dot::Destructible, 1}, {1384, 18384, Dot::SAM, 0}};
    if (view.Paint(points, pixels) != 2 || pixels[128 * 256 + 192] != 0xff58ffee ||
        pixels[64 * 256 + 128] != 0x80088020)
        return false;
    const std::vector<maptools::Point> distant{
        {1384 + 1792, 18384, Dot::Faction, 1}, {1384, 18384 + 1792, Dot::Destructible, 1},
        {1384 - 896 * 5, 18384, Dot::Faction, 1}};
    if (view.Paint(distant, pixels) != 1 || pixels[128 * 256 + 247] != 0xff58ffee ||
        pixels[128 * 256 + 128] || pixels[247 * 256 + 128] || pixels[128 * 256 + 9])
        return false;
    Put(ptr + 0x158, 0.5f);
    Put(ptr + 0x160, 0.f);
    Put(ptr + 0xd8, 0.25f);
    widget[0x94] = 128;
    if (!view.Read(widget) || view.range != 1792 || view.Paint(points, pixels) != 3 ||
        pixels[128 * 256 + 192] || pixels[160 * 256 + 128] != 0x802c8077 ||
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
    Put(row + 0x62, WORD{7});
    Progress completed;
    return ReadSettlements(table, table, false, true, completed) &&
        completed.reveal[1] == 0 && completed.completedSettlements.contains(1);
}
}

int main(int argc, char** argv)
{
    if (argc != 2 || !LoadCatalog("missing.csv").empty())
        return 1;
    const auto catalog = LoadCatalog(argv[1]);
    if (catalog.size() != 5364)
        return 1;
    unsigned pickups = 0;
    for (const auto& row : catalog)
    {
        if ((row.kind == 'R') != (static_cast<DWORD>(row.key) == 0x938A3A26u))
            return 6;
        pickups += row.kind == 'R';
        if (row.kind == 'F' || static_cast<DWORD>(row.key) == 0xFF07CBB3u)
            return 6;
    }
    if (pickups != 2181 || !CheckFactionItems())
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
    if (!CheckMarkerOwners() || !CheckClock())
        return 5;
    if (!CheckRadar())
        return 7;
    std::puts("Checked settlement discovery, completion, save records, marker ownership, radar and map timing.");
    return 0;
}
