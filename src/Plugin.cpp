#include "Completion.h"
#include "JC2Logging.h"
#include "JC2Handlers.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <vector>

namespace
{
constexpr DWORD kRegisterCursor = 0x1B5211;
constexpr DWORD kRegisterMethod = 0x69F7B0;
constexpr DWORD kReadNumber = 0x69EE90;
constexpr DWORD kPushNumber = 0x69FB20;
constexpr DWORD kDisplayWidth = 0xC8C684;
constexpr DWORD kDisplayHeight = 0xC8C688;

using Method = int(__cdecl*)(void*);
using Register = void(__cdecl*)(void*, const char*, Method);
using ReadNumber = float(__cdecl*)(void*, int, float);
using PushNumber = void(__cdecl*)(void*, float);

BYTE* image;
LONG initialized;
wchar_t logPath[MAX_PATH];

void ConfigureLogging()
{
    wchar_t file[MAX_PATH];
    const auto length = GetModuleFileNameW(nullptr, file, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return;
    auto* name = std::wcsrchr(file, L'\\');
    if (!name)
        return;
    ++name;
    const auto space = MAX_PATH - (name - file);
    if (wcscpy_s(name, space, L"JC2PanauMapTools.ini") || !jc2::logging::Enabled(file, L"Map"))
        return;
    if (!wcscpy_s(name, space, L"JC2PanauMapTools.log"))
        wcscpy_s(logPath, file);
}

void Log(const char* message)
{
    jc2::logging::Write(logPath, message);
}

struct Markers
{
    std::vector<maptools::Point> points;
    maptools::VisibleMarkers visible;
    unsigned liveCompleted{};
    ULONGLONG nextQuery{};
    ULONGLONG nextLog{};

    void Update(float x, float y, float z, float small, float large)
    {
        const auto previous = visible.nearest;
        visible.points.clear();
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || z >= 0)
            return;

        const auto now = GetTickCount64();
        if (now >= nextQuery)
        {
            points = maptools::Remaining(liveCompleted);
            for (auto& point : points)
                point.Center();
            nextQuery = now + 500;
        }

        const auto width = *reinterpret_cast<const DWORD*>(image + kDisplayWidth);
        const auto height = *reinterpret_cast<const DWORD*>(image + kDisplayHeight);
        const float aspect = width && height ? static_cast<float>(width) / static_cast<float>(height) : 16.0f / 9.0f;
        visible.Select(points, x, y, z, aspect);
        if (*logPath && now >= nextLog)
        {
            char message[256];
            const auto count = [&](maptools::Dot kind) {
                return std::count_if(visible.points.begin(), visible.points.end(),
                    [kind](const auto& point) { return point.kind == kind; });
            };
            sprintf_s(message, "Map camera (%.1f, %.1f, %.1f). Icon scales %.2f, %.2f. "
                "Showing %td pickups, %td destructibles, %td SAMs and %td faction items of %zu remaining points. "
                "Live objects excluded %u completed targets.",
                x, y, z, small, large, count(maptools::Dot::Resource), count(maptools::Dot::Destructible),
                count(maptools::Dot::SAM), count(maptools::Dot::Faction), points.size(), liveCompleted);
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
    const float index = read(state, 2, -3.0f);
    if (index == -2)
    {
        static thread_local ULONGLONG nextTrace{};
        const auto now = GetTickCount64();
        if (*logPath && now >= nextTrace)
        {
            char message[128];
            sprintf_s(message, "Camera Z %.1f. Arrow scale requested %.3f, applied %.3f.",
                read(state, 3, 0), read(state, 4, 0), read(state, 5, 0));
            Log(message);
            nextTrace = now + 1000;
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
                    markers.Update(x, y, z, read(state, 6, 0), read(state, 7, 0));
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
    {
        const std::lock_guard lock(mutex);
        const auto& visible = markers.visible.points;
        if (!(index >= 1 && index <= static_cast<float>(visible.size())) || index != std::floor(index))
            return 0;
        point = visible[static_cast<size_t>(index) - 1];
    }
    push(state, point.x);
    push(state, point.y);
    push(state, std::clamp(point.opacity, 0.0f, 1.0f));
    push(state, static_cast<float>(point.kind));
    return 4;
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

void __cdecl RegisterMethods(void* state, const char* name, Method cursor)
{
    const jc2::HandlerScope handler("PanauMapTools::RegisterMethods");
    const auto add = reinterpret_cast<Register>(image + kRegisterMethod);
    add(state, name, cursor);
    add(state, "GetMapPointV2", GetMapPoint);
    add(state, "GetMapDelta", GetMapDelta);
    Log("Registered Game:GetMapPointV2 and Game:GetMapDelta.");
}

bool SupportedGame()
{
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->FileHeader.TimeDateStamp != 0x4C1B5791 || nt->OptionalHeader.SizeOfImage != 0x10D2000)
        return false;

    const auto* call = image + kRegisterCursor;
    return !std::memcmp(call - 1, "\x56\xe8\x9a\xa5\x4e\x00", 6) &&
        !std::memcmp(image + kRegisterMethod, "\x8b\x44\x24\x08\x56\x8b\x74\x24\x08", 9) &&
        !std::memcmp(image + kReadNumber, "\x51\x56\x8b\x74\x24\x0c\x57\x56", 8) &&
        !std::memcmp(image + kPushNumber, "\xd9\x44\x24\x08\x8b\x44\x24\x04", 8);
}
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1))
        return;
    ConfigureLogging();
    image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!SupportedGame())
    {
        Log("Unsupported executable or modified Lua registration.");
        return;
    }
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
}
