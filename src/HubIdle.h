#pragma once

// With Baka Motion Data Pack installed, a scene OEncounters started keeps its mood between animations: in the standing
// hubs, one man and one woman play a Baka pair that suits the encounter instead of OStim's neutral standing idle.
namespace OE::HubIdle
{
    void Detect();  // kDataLoaded

    // The scene about to start (OEScene.Launch, any thread). An empty kind clears it: the scene did not start.
    void SceneStarting(const std::string& a_kind, const std::string& a_intent, const std::vector<RE::Actor*>& a_main);

    void OnSceneAnimation();  // any thread: OStim has sent an animation to the player's scene
    void Tick(float a_delta);
    void Clear();             // the player's scene ended, or a load
}
