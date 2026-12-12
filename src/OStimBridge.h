#pragma once

// OStim's thread interface (Framework Unifier's OStim adapter answers it too).
namespace OE::OStimBridge
{
    void Init();  // kPostLoad
    bool IsPresent();
    bool IsPlayerSceneRunning();
}
