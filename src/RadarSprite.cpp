#include "RadarSprite.h"
#include "StockEntry.h"

#include <atomic>

namespace maptools
{
namespace
{
std::atomic<const RadarSprite*> mask{};

constexpr int slots[]{10, 13, 23, 24, 25, 26};
using Badges = std::array<RadarBadge, std::size(slots)>;
std::atomic<const Badges*> badges{};

Badges ReadBadges(const std::filesystem::path& game)
{
    using namespace jc2;
    const auto bundle = Inflate(ReadStockEntry(game / "archives_win32/pc0.tab", 0x481771EE));
    const auto dds = BundleMember(bundle, "hud_tin_dif.dds");
    Require(dds.size() == 128 + 512 * 128 * 4 && U32(dds, 0) == 0x20534444 && U32(dds, 4) == 124 &&
            U32(dds, 12) == 128 && U32(dds, 16) == 512 && U32(dds, 84) == 0 && U32(dds, 88) == 32 &&
            U32(dds, 92) == 0xFF0000 && U32(dds, 96) == 0xFF00 && U32(dds, 100) == 0xFF &&
            U32(dds, 104) == 0xFF000000, "Invalid HUD icon atlas");

    // Average 2x2 texels after premultiplying so transparent edges retain their colour.
    Badges result;
    for (unsigned i = 0; i < result.size(); ++i)
    {
        const int origin = (slots[i] / 12 * 512 + slots[i] % 12) * 40;
        for (int y = 0; y < RadarBadge::side; ++y)
            for (int x = 0; x < RadarBadge::side; ++x)
            {
                unsigned alpha = 0, b = 0, g = 0, r = 0;
                for (int delta : {0, 1, 512, 513})
                {
                    const auto pixel = dds.data() + 128 + (origin + y * 1024 + x * 2 + delta) * 4;
                    alpha += pixel[3];
                    b += pixel[0] * pixel[3];
                    g += pixel[1] * pixel[3];
                    r += pixel[2] * pixel[3];
                }
                result[i].pixels[y * RadarBadge::side + x] = ((alpha + 2) / 4 << 24) |
                    ((r + 510) / 1020 << 16) | ((g + 510) / 1020 << 8) | ((b + 510) / 1020);
            }
    }
    return result;
}

RadarSprite Collectible(const std::filesystem::path& game)
{
    using namespace jc2;
    const auto bundle = Inflate(ReadStockEntry(game / "archives_win32/pc0.tab", 0xFC60DCC1));
    const auto dds = BundleMember(bundle, "hud_icon_collect_dif.dds");
    Require(dds.size() == 128 + 1024 && U32(dds, 0) == 0x20534444 && U32(dds, 4) == 124 &&
            U32(dds, 12) == 32 && U32(dds, 16) == 32 && U32(dds, 84) == 0x35545844, "Invalid radar icon");

    RadarSprite sprite{};
    // The first eight bytes of each BC3 block encode sixteen 3-bit alpha indices and their endpoints.
    for (unsigned block = 0; block < 64; ++block)
    {
        const unsigned offset = 128 + block * 16;
        unsigned levels[8]{dds[offset], dds[offset + 1], 0, 0, 0, 0, 0, 255};
        const unsigned steps = levels[0] > levels[1] ? 7 : 5;
        for (unsigned i = 1; i < steps; ++i)
            levels[i + 1] = ((steps - i) * levels[0] + i * levels[1]) / steps;
        auto indices = U32(dds, offset + 2) | (std::uint64_t(U16(dds, offset + 6)) << 32);
        const unsigned start = block / 8 * 128 + block % 8 * 4;
        for (unsigned i = 0; i < 16; ++i, indices >>= 3)
            sprite[start + i / 4 * 32 + i % 4] = static_cast<std::uint8_t>(levels[indices & 7]);
    }
    return sprite;
}
}

bool LoadRadarSprite(const std::filesystem::path& game) noexcept
{
    try
    {
        static const auto sprite = Collectible(game);
        mask.store(&sprite);
        static const auto icons = ReadBadges(game);
        badges.store(&icons);
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

const RadarSprite* RadarMask()
{
    return mask.load();
}

const RadarBadge* RadarIcon(int slot)
{
    const auto* atlas = badges.load();
    if (atlas)
        for (unsigned i = 0; i < atlas->size(); ++i)
            if (slot == slots[i])
                return &(*atlas)[i];
    return nullptr;
}
}
