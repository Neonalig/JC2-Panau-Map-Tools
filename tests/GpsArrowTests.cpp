#include "../src/GpsArrows.h"

#include <cmath>
#include <cstdio>

namespace
{
using namespace maptools;

bool CheckLookAhead()
{
    return LookAhead(30.0f, 0.0f) == 0.0f && LookAhead(0.0f, 6.0f) == kMinimumLookAhead &&
        LookAhead(5.0f, 6.0f) == kMinimumLookAhead && LookAhead(50.0f, 6.0f) == 300.0f &&
        LookAhead(NAN, 6.0f) == kMinimumLookAhead;
}

// Drives along X for the given time at the speed, with the arrows pointing along +X.
bool Drive(WrongWay& state, float& x, float speed, float seconds, float arrowX = 1.0f)
{
    constexpr float dt = 1.0f / 60.0f;
    bool changed = false;
    for (float t = 0; t < seconds; t += dt)
    {
        x += speed * dt;
        changed |= state.Update(x, 0.0f, dt, arrowX, 0.0f);
    }
    return changed;
}

bool CheckWrongWay()
{
    WrongWay state;
    float x = 0;
    if (Drive(state, x, 20.0f, 2.0f) || state.Away())
        return false;
    // Reversing past the threshold turns the arrows red.
    if (!Drive(state, x, -20.0f, 2.0f) || !state.Away())
        return false;
    // Stopping returns the stock colour.
    if (!Drive(state, x, 0.0f, 2.0f) || state.Away())
        return false;
    // Walking pace never counts.
    if (Drive(state, x, -2.0f, 3.0f) || state.Away())
        return false;
    // No arrow direction never counts.
    if (Drive(state, x, -20.0f, 2.0f, 0.0f) || state.Away())
        return false;
    Drive(state, x, -20.0f, 2.0f);
    if (!state.Away())
        return false;
    // A teleport clears the state.
    state.Update(x + 5000.0f, 0.0f, 1.0f / 60.0f, 1.0f, 0.0f);
    if (state.Away())
        return false;
    state.Reset();
    return !state.Update(10.0f, 0.0f, 0.1f, 1.0f, 0.0f) && state.Speed() == 0.0f;
}

bool CheckWrongWayHysteresis()
{
    WrongWay state;
    float x = 0;
    Drive(state, x, -20.0f, 2.0f);
    if (!state.Away())
        return false;
    // Driving across the arrows, at 90 degrees, clears the result.
    constexpr float dt = 1.0f / 60.0f;
    float z = 0;
    for (int i = 0; i < 120; ++i)
    {
        z += 20.0f * dt;
        state.Update(x - 0.0001f * static_cast<float>(i), z, dt, 1.0f, 0.0f);
    }
    return !state.Away();
}

bool Near(float a, float b)
{
    return std::fabs(a - b) < 0.001f;
}

bool CheckCourse()
{
    // Travelling along +X against a route whose arrows point along -X.
    const auto ahead = Course(0.0f, 0.0f, 20.0f, 0.0f, 50.0f, 10.0f, -1.0f, 0.0f);
    if (!ahead.oncoming || !Near(ahead.along, 50.0f) || !Near(ahead.facing, -1.0f))
        return false;
    // Arrows already passed point on toward the destination and stay the stock colour.
    const auto behind = Course(0.0f, 0.0f, 20.0f, 0.0f, -50.0f, 0.0f, -1.0f, 0.0f);
    if (behind.oncoming || !Near(behind.along, -50.0f) || !Near(behind.facing, -1.0f))
        return false;
    // An arrow ahead pointing the way you travel is not oncoming, whatever its length.
    const auto along = Course(0.0f, 0.0f, 20.0f, 0.0f, 50.0f, 0.0f, 2.0f, 0.0f);
    if (along.oncoming || !Near(along.facing, 1.0f))
        return false;
    // Diagonal travel measures along the velocity.
    const auto diagonal = Course(10.0f, 10.0f, 3.0f, 4.0f, 13.0f, 14.0f, -0.6f, -0.8f);
    if (!diagonal.oncoming || !Near(diagonal.along, 5.0f) || !Near(diagonal.facing, -1.0f))
        return false;
    const auto stopped = Course(0.0f, 0.0f, 0.0f, 0.0f, 50.0f, 0.0f, -1.0f, 0.0f);
    const auto pointless = Course(0.0f, 0.0f, 20.0f, 0.0f, 50.0f, 0.0f, 0.0f, 0.0f);
    return !stopped.oncoming && stopped.along == 0.0f && !pointless.oncoming;
}

bool CheckWrongWayVelocity()
{
    WrongWay state;
    float x = 0;
    Drive(state, x, -20.0f, 2.0f);
    return state.Away() && std::fabs(state.VelocityX() + 20.0f) < 0.1f && state.VelocityZ() == 0.0f;
}

bool CheckRouteOrder()
{
    constexpr float dt = 1.0f / 60.0f;
    RouteOrder order;
    // Bunched or sideways arrows never decide the first order.
    if (order.Update(dt, 30.0f, 1.0f) || order.Update(dt, 75.0f, 0.3f) || order.Direction() != 0)
        return false;
    if (!order.Update(dt, 74.0f, 0.95f) || order.Direction() != 1)
        return false;
    // Arrows bunched at the route end point any way and are ignored.
    for (int i = 0; i < 120; ++i)
        if (order.Update(dt, 20.0f + static_cast<float>(i % 3), -1.0f))
            return false;
    // A full-spacing reversal flickering with agreeing samples never switches.
    for (int i = 0; i < 120; ++i)
        if (order.Update(dt, 75.0f, i % 2 ? -1.0f : 1.0f))
            return false;
    // A sustained reversal switches after one second.
    float held = 0.0f;
    while (!order.Update(dt, 75.0f, -0.9f))
    {
        held += dt;
        if (held > 2.0f)
            return false;
    }
    return order.Direction() == -1 && held >= 0.95f;
}

bool CheckClassify()
{
    int a, b, c, d;
    return Classify(&a, nullptr, &b, &c, false) == ChainStep::Reset &&
        Classify(&a, &a, &b, &c, false) == ChainStep::None &&
        Classify(&a, &a, &b, &c, true) == ChainStep::Reset &&
        Classify(&b, &a, &b, &c, true) == ChainStep::Forward &&
        Classify(&c, &a, &b, &c, true) == ChainStep::Backward &&
        Classify(&d, &a, &b, &c, true) == ChainStep::Reset;
}

bool CheckChain()
{
    ArrowChain chain(4);
    std::vector<std::size_t> moved;
    chain.Step(ChainStep::Reset, moved);
    if (moved.size() != 4)
        return false;
    chain.Step(ChainStep::None, moved);
    if (!moved.empty())
        return false;
    chain.Step(ChainStep::Forward, moved);
    if (moved != std::vector<std::size_t>{0} || chain.Position(0) != 3 || chain.Position(1) != 0)
        return false;
    chain.Step(ChainStep::Backward, moved);
    if (moved != std::vector<std::size_t>{0} || chain.Position(0) != 0 || chain.Position(3) != 3)
        return false;
    ArrowChain empty;
    empty.Step(ChainStep::Forward, moved);
    return moved.empty();
}
}

int main()
{
    const struct
    {
        const char* name;
        bool (*check)();
    } checks[]{
        {"look-ahead distance", CheckLookAhead},
        {"wrong-way detection", CheckWrongWay},
        {"wrong-way hysteresis", CheckWrongWayHysteresis},
        {"wrong-way velocity", CheckWrongWayVelocity},
        {"oncoming arrow course", CheckCourse},
        {"route order", CheckRouteOrder},
        {"chain step classification", CheckClassify},
        {"extra arrow chain", CheckChain},
    };
    int failures = 0;
    for (const auto& check : checks)
        if (!check.check())
        {
            std::printf("Failed %s.\n", check.name);
            ++failures;
        }
    return failures;
}
