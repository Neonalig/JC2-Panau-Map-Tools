#include "Completion.h"
#include "JC2Logging.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

namespace
{
constexpr DWORD kRegisterCursor = 0x1B5211;
constexpr DWORD kRegisterMethod = 0x69F7B0;
constexpr DWORD kReadNumber = 0x69EE90;
constexpr DWORD kPushNumber = 0x69FB20;
constexpr DWORD kDisplayWidth = 0xC8C684;
constexpr DWORD kDisplayHeight = 0xC8C688;
constexpr size_t kMaxDots = 128;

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
    std::vector<maptools::Point> visible;
    ULONGLONG nextQuery{};
    ULONGLONG nextLog{};

    void Update(float x, float y, float z)
    {
        visible.clear();
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || z >= 0)
            return;

        const auto now = GetTickCount64();
        if (now >= nextQuery)
        {
            points = maptools::Remaining();
            for (auto& point : points)
            {
                point.x -= 16384.0f;
                point.y = 16384.0f - point.y;
            }
            nextQuery = now + 500;
        }

        // The map fits 32768 metres vertically at Z=-39800. Keep a margin for the dot radius.
        const auto width = *reinterpret_cast<const DWORD*>(image + kDisplayWidth);
        const auto height = *reinterpret_cast<const DWORD*>(image + kDisplayHeight);
        const float aspect = width && height ? static_cast<float>(width) / static_cast<float>(height) : 16.0f / 9.0f;
        const float halfHeight = -z * (16384.0f / 39800.0f);
        for (const auto& point : points)
        {
            if (point.opacity > 0 && std::abs(point.x - x) <= halfHeight * aspect + 32 &&
                std::abs(point.y - y) <= halfHeight + 32)
                visible.push_back(point);
        }
        if (visible.size() > kMaxDots)
        {
            const auto distance = [x, y](const maptools::Point& p) {
                return (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
            };
            std::nth_element(visible.begin(), visible.begin() + kMaxDots, visible.end(),
                [&](const auto& a, const auto& b) { return distance(a) < distance(b); });
            visible.resize(kMaxDots);
        }
        if (*logPath && now >= nextLog)
        {
            char message[160];
            sprintf_s(message, "Map camera (%.1f, %.1f, %.1f). Showing %zu of %zu remaining points.",
                x, y, z, visible.size(), points.size());
            Log(message);
            nextLog = now + 2000;
        }
    }
};

int __cdecl GetMapPoint(void* state)
{
    const auto read = reinterpret_cast<ReadNumber>(image + kReadNumber);
    const auto push = reinterpret_cast<PushNumber>(image + kPushNumber);
    static thread_local Markers markers;
    const float index = read(state, 2, -1.0f);
    if (index == 0)
    {
        try
        {
            markers.Update(read(state, 3, 0), read(state, 4, 0), read(state, 5, 0));
        }
        catch (...)
        {
            markers.visible.clear();
            Log("Could not refresh completion points.");
        }
        push(state, static_cast<float>(markers.visible.size()));
        return 1;
    }
    if (!(index >= 1 && index <= static_cast<float>(markers.visible.size())) || index != std::floor(index))
        return 0;
    const auto& point = markers.visible[static_cast<size_t>(index) - 1];
    push(state, point.x);
    push(state, point.y);
    push(state, std::clamp(point.opacity, 0.0f, 1.0f));
    push(state, point.resource ? 1.0f : 0.0f);
    return 4;
}

void __cdecl RegisterMethods(void* state, const char* name, Method cursor)
{
    const auto add = reinterpret_cast<Register>(image + kRegisterMethod);
    add(state, name, cursor);
    add(state, "GetMapPoint", GetMapPoint);
    Log("Registered Game:GetMapPoint.");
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
