#pragma once

#include <cstddef>
#include <vector>

namespace maptools
{
/// <summary>Spacing in metres between the stock 3D GPS arrows along the route.</summary>
constexpr float kArrowSpacing = 75.0f;

/// <summary>Shortest look-ahead in metres, used at low speed.</summary>
constexpr float kMinimumLookAhead = 120.0f;

/// <summary>Returns how far ahead GPS arrows stay visible, in metres.</summary>
/// <param name="speed">Player speed in metres per second.</param>
/// <param name="seconds">Look-ahead time. Zero keeps the stock arrows only and returns zero.</param>
float LookAhead(float speed, float seconds);

/// <summary>Detects travel against the direction the GPS arrows point.</summary>
/// <remarks>Smooths the velocity and the heading so turning and braking do not flicker the result.</remarks>
class WrongWay
{
public:
    /// <param name="x">Player world X.</param>
    /// <param name="z">Player world Z.</param>
    /// <param name="dt">Seconds since the previous update.</param>
    /// <param name="directionX">World X of the unit vector the nearest arrow points along, or 0 with directionZ 0 for none.</param>
    /// <param name="directionZ">World Z of the same vector.</param>
    /// <returns>True when the result changed.</returns>
    bool Update(float x, float z, float dt, float directionX, float directionZ);

    /// <summary>Forgets the previous position after a gap in updates.</summary>
    void Reset();

    bool Away() const { return away; }
    float Speed() const;
    float Heading() const { return heading; }
    /// <summary>Smoothed velocity in metres per second.</summary>
    float VelocityX() const { return velocityX; }
    float VelocityZ() const { return velocityZ; }

private:
    bool away{}, tracked{};
    float lastX{}, lastZ{}, velocityX{}, velocityZ{}, heading{1.0f};
};

/// <summary>Where an arrow sits relative to the player's travel.</summary>
struct ArrowCourse
{
    /// <summary>Metres ahead of the player along the travel direction. Negative is behind.</summary>
    float along;
    /// <summary>Cosine between the arrow and the travel direction. Negative points back at the player.</summary>
    float facing;
    /// <summary>True when the arrow is ahead and points back against the travel direction.</summary>
    bool oncoming;
};

/// <summary>Measures an arrow against the player's position and velocity.</summary>
/// <param name="forwardX">World X of the direction the arrow points.</param>
/// <param name="forwardZ">World Z of the same direction.</param>
/// <returns>All zero and not oncoming when the player or the arrow has no direction.</returns>
ArrowCourse Course(float playerX, float playerZ, float velocityX, float velocityZ, float arrowX, float arrowZ,
    float forwardX, float forwardZ);

/// <summary>Infers whether the stock route order runs toward the destination from the near and next arrows.</summary>
/// <remarks>
/// Only a full 75 m spacing pointing clearly along or against the near arrow counts, which skips arrows bunched at the
/// route end and across sharp bends. A known order changes after one second of agreeing samples.
/// </remarks>
class RouteOrder
{
public:
    /// <param name="dt">Seconds since the previous update.</param>
    /// <param name="spacing">Metres between the near arrow and the next arrow in route order.</param>
    /// <param name="cosine">Cosine between that offset and the direction the near arrow points.</param>
    /// <returns>True when the direction changed.</returns>
    bool Update(float dt, float spacing, float cosine);

    /// <summary>1 toward the destination, -1 away from it, 0 before the first usable sample.</summary>
    int Direction() const { return direction; }

private:
    int direction{};
    float held{};
};

/// <summary>How the stock arrow chain moved since the previous update.</summary>
enum class ChainStep
{
    None,
    Forward,
    Backward,
    Reset,
};

/// <summary>Classifies a change of the stock arrow nearest the player.</summary>
/// <param name="nearest">Arrow object in the stock near slot.</param>
/// <param name="previous">Arrow object that was in the near slot.</param>
/// <param name="ahead">Arrow object that was one step toward the destination.</param>
/// <param name="behind">Arrow object that was one step away from the destination.</param>
/// <param name="anchorMoved">True when the near slot's route position changed.</param>
ChainStep Classify(const void* nearest, const void* previous, const void* ahead, const void* behind, bool anchorMoved);

/// <summary>Orders the extra arrows by their distance along the route beyond the stock arrow ahead.</summary>
/// <remarks>Position i sits (i + 2) arrow spacings from the stock near arrow, toward the destination.</remarks>
class ArrowChain
{
public:
    explicit ArrowChain(std::size_t count = 0);

    /// <summary>Applies a stock chain step and lists the extras that need a new route position.</summary>
    /// <param name="moved">Receives extra indices to place.</param>
    void Step(ChainStep step, std::vector<std::size_t>& moved);

    /// <summary>Returns the chain position of an extra.</summary>
    std::size_t Position(std::size_t extra) const;

    const std::vector<std::size_t>& Order() const { return order; }

private:
    std::vector<std::size_t> order;
};
}
