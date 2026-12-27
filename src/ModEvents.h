#pragma once

// Mod events. Main thread only.
namespace OE::ModEvents
{
    void Install();  // listens for Animus_OnBlackout, OStim's scene ends and when NPCs start and stop speaking

    // Whether the player scene that just ended is about to restart with actors added, removed or swapped.
    bool TakeSceneSwap();
}
