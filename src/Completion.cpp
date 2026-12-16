#include "Completion.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>

namespace
{
using Key = std::uint64_t;
using Address = std::uintptr_t;
using Keys = std::unordered_set<Key>;

struct Entry
{
    Key key;
    DWORD settlement;
    char kind;
    float x, y;
};

struct Progress
{
    Keys resources, triggers, bits, unset;
    std::unordered_map<DWORD, float> reveal;
};

std::vector<Entry> LoadCatalog(const std::filesystem::path& file)
{
    std::ifstream input(file);
    std::vector<Entry> entries;
    Entry row{};
    char a, b, c, d;
    while (input >> std::hex >> row.key >> a >> row.settlement >> b >> row.kind >> c >> row.x >> d >> row.y)
    {
        if (a != ',' || b != ',' || c != ',' || d != ',' || entries.size() >= 5364 ||
            !(row.x >= 0 && row.x <= 32768 && row.y >= 0 && row.y <= 32768))
            return {};
        entries.push_back(row);
    }
    if (entries.size() != 5364 || !input.eof())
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

float Reveal(unsigned done, unsigned total, bool fog)
{
    if (!total || done >= total)
        return 0;
    if (!fog)
        return 1;
    // Match GetSettlementPDAName's displayed percent so dots and icons crossfade together.
    const float rounded = std::ceil(static_cast<float>(done) * 100.0f / static_cast<float>(total));
    const float percent = std::trunc(rounded * 0.01f * 100.0f);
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
        if (strongholds)
        {
            const auto info = Read<Address>(icon + 8);
            if (!info || Read<WORD>(info + 4) != 32 || (Read<DWORD>(icon + 0x30) & 0x24) != 0x24)
                continue;
            id = Read<DWORD>(icon + 0x20);
        }
        else
        {
            id = Read<DWORD>(icon + 0x54);
            if (id >= Read<DWORD>(handler + 0x14) || id > 4096 ||
                !Read<BYTE>(Read<Address>(handler + 0x18) + id * 0x28 + 8))
                continue;
        }
        progress.reveal[id] = Reveal(Read<WORD>(icon + 0x62), Read<WORD>(icon + 0x60), fog);
    }
    return true;
}

bool Snapshot(Address base, bool fog, Progress& progress)
{
    // The PDA may still be open while a save is unloaded.
    __try
    {
        const auto save = Read<Address>(base + 0xD8FC34);
        const auto map = Read<Address>(base + 0xD90C6C);
        const auto handler = Read<Address>(base + 0xD90498);
        return save && map && handler &&
            ReadSettlements(map + 0x38, handler, false, fog, progress) &&
            ReadSettlements(map + 0x28, handler, true, fog, progress) &&
            ReadTree(save + 0x228, false, progress.resources) &&
            ReadTree(save + 0x698 + 0x24, true, progress.triggers) &&
            ReadBits(save + 0x30, progress);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return false;
    }
}

std::vector<maptools::Point> Filter(const std::vector<Entry>& catalog, const Progress& progress)
{
    std::vector<maptools::Point> points;
    for (const auto& row : catalog)
    {
        const auto found = progress.reveal.find(row.settlement);
        if (found == progress.reveal.end() || found->second <= 0)
            continue;
        const Keys* completed;
        switch (row.kind)
        {
        case 'R': completed = &progress.resources; break;
        case 'B': completed = &progress.bits; break;
        case 'I': completed = &progress.unset; break;
        case 'T': completed = &progress.triggers; break;
        default: continue;
        }
        if (!completed->count(row.key))
            points.push_back({row.x, row.y, row.kind == 'R', found->second});
    }
    return points;
}
}

std::vector<maptools::Point> maptools::Remaining() noexcept
{
    try
    {
        wchar_t path[MAX_PATH];
        const auto length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return {};
        const auto game = std::filesystem::path(path).parent_path();
        static const auto catalog = LoadCatalog(game / L"JC2PanauMapTools" / L"settlements.csv");
        const auto ini = game / L"JC2PanauMapTools.ini";
        const bool fog = GetPrivateProfileIntW(L"Map", L"FogOfWar", 1, ini.c_str()) != 0;
        Progress progress;
        if (catalog.empty() || !Snapshot(reinterpret_cast<Address>(GetModuleHandleW(nullptr)), fog, progress))
            return {};
        return Filter(catalog, progress);
    }
    catch (...)
    {
        return {};
    }
}
