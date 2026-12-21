#pragma once

// With SkyrimNet, where NPCs hear, remember and talk about what happens, nothing sexual starts while a child is awake within
// earshot. A sleeping child holds nothing back, but no scene is placed right beside one. Without SkyrimNet these are always
// false: the encounters stay as they were ported.
namespace OE::Children
{
    bool AwakeNear(RE::TESObjectREFR* a_center);              // within SkyrimNet's hearing range
    bool Beside(RE::TESObjectREFR* a_place, float a_radius);  // awake or asleep
    void Notice();                                            // tells the player why nothing happens
}
