#pragma once

// The first stages of the installed animations tagged rape or forced. Packs mark them "noRandomSelection", which
// OStim's random pick skips, and OStim has no function that lists them.
namespace OE::ForcedScenes
{
    void BuildAsync();  // kDataLoaded

    // Packs name an animation's stages Name-1, Name-2 and so on. Any other ID comes back unchanged.
    std::string FirstStageOf(const std::string& a_id);

    // IDs whose sexes fit these actors in order, shuffled. OStim still has to confirm the fit (OEScene.Fits).
    std::vector<std::string> For(const std::vector<RE::Actor*>& a_sorted, std::string_view a_furniture);
}
