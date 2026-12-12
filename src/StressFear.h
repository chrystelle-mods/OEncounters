#pragma once

// Stress and Fear (soft-dep) bridge: its Stress_Total / Stress_Enabled globals.
namespace OE::StressFear
{
    [[nodiscard]] bool Available();

    // Current stress (0-100), or -1 when S&F is absent or its stress system is disabled.
    [[nodiscard]] float Current();

    // Clamp to 0-100 and notify with the amount applied. Main thread only.
    void Change(float a_delta);
}
