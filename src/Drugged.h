#pragma once

// The "Drugged" effect and the robbery, shared by surrender and the drunk approaches. Main thread only.
namespace OE::Drugged
{
    void Apply();
    void RobGold();

    void Tick();    // ends the screen blur with the effect
    void OnLoad();  // the save can hold the blur without the effect, or the reverse
}
