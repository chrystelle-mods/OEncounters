#pragma once

// Off-screen couples: married and courting NPC couples who are not loaded have sex now and then, decided by their
// mood (Animus) and reported to Animus as off-screen sex, so pregnancy mods can roll conception. Main thread only.
namespace OE::Offscreen
{
    void Tick();  // about twice a second; polls every few game days

    inline constexpr std::uint32_t kRecord  = 'OFFS';
    inline constexpr std::uint32_t kVersion = 1;
    void Save(SKSE::SerializationInterface* a_intfc);
    void Load(SKSE::SerializationInterface* a_intfc);
    void Revert();
}
