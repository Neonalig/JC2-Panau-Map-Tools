#include "GpsArrows.h"

#include <algorithm>
#include <cmath>

namespace maptools
{
namespace
{
// Below this speed in metres per second the arrows keep their stock colour.
constexpr float kMovingSpeed = 3.0f;
// Faster position changes are teleports, such as extraction or a respawn.
constexpr float kTeleportSpeed = 200.0f;
constexpr float kVelocitySmoothing = 0.3f;
constexpr float kHeadingSmoothing = 0.4f;
// Heading cosines. Entering needs more than 120 degrees off the arrows, leaving less than about 100.
constexpr float kAwayEnter = -0.5f;
constexpr float kAwayLeave = -0.2f;

float Blend(float dt, float seconds)
{
    return 1.0f - std::exp(-dt / seconds);
}
}

float LookAhead(float speed, float seconds)
{
    if (!(seconds > 0.0f))
        return 0.0f;
    return std::max(kMinimumLookAhead, std::isfinite(speed) ? speed * seconds : 0.0f);
}

bool WrongWay::Update(float x, float z, float dt, float directionX, float directionZ)
{
    if (!(dt > 0.0f) || !std::isfinite(x) || !std::isfinite(z))
        return false;
    const bool before = away;
    if (!tracked)
    {
        tracked = true;
        lastX = x;
        lastZ = z;
        return false;
    }
    const float stepX = (x - lastX) / dt;
    const float stepZ = (z - lastZ) / dt;
    lastX = x;
    lastZ = z;
    if (std::hypot(stepX, stepZ) > kTeleportSpeed)
    {
        velocityX = velocityZ = 0.0f;
        heading = 1.0f;
        away = false;
        return before != away;
    }
    const float blend = Blend(dt, kVelocitySmoothing);
    velocityX += (stepX - velocityX) * blend;
    velocityZ += (stepZ - velocityZ) * blend;
    const float speed = Speed();
    const float length = std::hypot(directionX, directionZ);
    if (speed < kMovingSpeed || !(length > 0.0f))
    {
        heading = 1.0f;
        away = false;
        return before != away;
    }
    const float cosine = (velocityX * directionX + velocityZ * directionZ) / (speed * length);
    heading += (cosine - heading) * Blend(dt, kHeadingSmoothing);
    if (!away && heading < kAwayEnter)
        away = true;
    else if (away && heading > kAwayLeave)
        away = false;
    return before != away;
}

void WrongWay::Reset()
{
    tracked = away = false;
    velocityX = velocityZ = 0.0f;
    heading = 1.0f;
}

float WrongWay::Speed() const
{
    return std::hypot(velocityX, velocityZ);
}

ArrowCourse Course(float playerX, float playerZ, float velocityX, float velocityZ, float arrowX, float arrowZ,
    float forwardX, float forwardZ)
{
    const float speed = std::hypot(velocityX, velocityZ);
    const float length = std::hypot(forwardX, forwardZ);
    if (!(speed > 0.0f) || !(length > 0.0f))
        return {};
    const float along = ((arrowX - playerX) * velocityX + (arrowZ - playerZ) * velocityZ) / speed;
    const float facing = (forwardX * velocityX + forwardZ * velocityZ) / (speed * length);
    return {along, facing, along > 0.0f && facing < 0.0f};
}

bool RouteOrder::Update(float dt, float spacing, float cosine)
{
    constexpr float kSpacingTolerance = 15.0f;
    constexpr float kClearCosine = 0.7f;
    constexpr float kSwitchSeconds = 1.0f;
    const bool usable = std::fabs(spacing - kArrowSpacing) <= kSpacingTolerance && std::fabs(cosine) >= kClearCosine;
    const int sign = cosine > 0.0f ? 1 : -1;
    if (!usable || sign == direction)
    {
        held = 0.0f;
        return false;
    }
    if (direction)
    {
        held += std::max(dt, 0.0f);
        if (held < kSwitchSeconds)
            return false;
    }
    direction = sign;
    held = 0.0f;
    return true;
}

ChainStep Classify(const void* nearest, const void* previous, const void* ahead, const void* behind, bool anchorMoved)
{
    if (!previous)
        return ChainStep::Reset;
    if (nearest != previous)
        return nearest == ahead ? ChainStep::Forward : nearest == behind ? ChainStep::Backward : ChainStep::Reset;
    return anchorMoved ? ChainStep::Reset : ChainStep::None;
}

ArrowChain::ArrowChain(std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i)
        order.push_back(i);
}

void ArrowChain::Step(ChainStep step, std::vector<std::size_t>& moved)
{
    moved.clear();
    if (order.empty())
        return;
    switch (step)
    {
    case ChainStep::None:
        return;
    case ChainStep::Forward:
        // The first extra now duplicates the new stock arrow ahead, so it moves to the far end.
        std::rotate(order.begin(), order.begin() + 1, order.end());
        moved.push_back(order.back());
        return;
    case ChainStep::Backward:
        std::rotate(order.rbegin(), order.rbegin() + 1, order.rend());
        moved.push_back(order.front());
        return;
    case ChainStep::Reset:
        moved = order;
        return;
    }
}

std::size_t ArrowChain::Position(std::size_t extra) const
{
    return static_cast<std::size_t>(std::find(order.begin(), order.end(), extra) - order.begin());
}
}
