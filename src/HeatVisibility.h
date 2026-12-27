#pragma once

#include <atomic>

namespace maptools
{
/// <summary>Shares the HUD's radar cover state with the overlay renderer.</summary>
class HeatVisibility
{
    std::atomic<bool> covered{};

public:
    /// <summary>Receives the active flag from the minimap script.</summary>
    void Update(float active) { covered.store(active > 0); }

    /// <summary>Returns true until the heat alarm background finishes fading.</summary>
    bool Covered() const { return covered.load(); }
};
}
