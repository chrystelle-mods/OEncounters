#pragma once

// Tells the installed pregnancy mods about a couple's off-screen sex: OMania, Fertility Mode (v3, Fixes and Tweaks,
// Reloaded), Beeing Female NG and SGO4IF. Whether anyone conceives is up to their own rules and settings. Main thread only.
namespace OE::PregnancyMods
{
    void Report(RE::Actor* a_first, RE::Actor* a_second);  // queued
    void Tick();                                           // every half second; tells them about one couple
    void Revert();
}
