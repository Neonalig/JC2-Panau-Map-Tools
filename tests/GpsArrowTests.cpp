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
