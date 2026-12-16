#pragma once

#include <vector>

namespace maptools
{
struct Point
{
    float x, y;
    bool resource;
    float opacity;
};

std::vector<Point> Remaining() noexcept;
}
