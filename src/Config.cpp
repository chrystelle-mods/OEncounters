#include "Config.h"

#include "AnimusLink.h"
#include "Forms.h"
#include "OStimBridge.h"

#include <nlohmann/json.hpp>

#include <fstream>

namespace
{
    using json = nlohmann::json;

    const std::filesystem::path kPath =
        std::filesystem::path("Data") / "SKSE" / "Plugins" / "OEncounters_Settings.json";

    template <class C, class F>
    void ForEach(C& a_c, F&& a_f)
    {
        a_f("surrenderEnabled", a_c.surrenderEnabled);
        a_f("surrenderKey", a_c.surrenderKey);
        a_f("surrenderMales", a_c.surrenderMales);
        a_f("surrenderFemales", a_c.surrenderFemales);
        a_f("surrenderCreatures", a_c.surrenderCreatures);
        a_f("surrenderDruggedChance", a_c.surrenderDruggedChance);
        a_f("surrenderRobbedChance", a_c.surrenderRobbedChance);
        a_f("surrenderStress", a_c.surrenderStress);
        a_f("druggedSeconds", a_c.druggedSeconds);
        a_f("drunkApproaches", a_c.drunkApproaches);
        a_f("drunkAllowFemale", a_c.drunkAllowFemale);
        a_f("drunkAllowMale", a_c.drunkAllowMale);
        a_f("drunkGenderDefaulted", a_c.drunkGenderDefaulted);
        a_f("drunkAllowFollowers", a_c.drunkAllowFollowers);
        a_f("drunkNoRepeatOffenders", a_c.drunkNoRepeatOffenders);
        a_f("drunkApproachChance", a_c.drunkApproachChance);
        a_f("drunkApproachTimeout", a_c.drunkApproachTimeout);
        a_f("drunkAskSexChance", a_c.drunkAskSexChance);
        a_f("drunkAllowAssault", a_c.drunkAllowAssault);
        a_f("drunkAssaultChance", a_c.drunkAssaultChance);
        a_f("drunkResistRoll", a_c.drunkResistRoll);
        a_f("drunkResistDifficulty", a_c.drunkResistDifficulty);
        a_f("drunkDebugNotifications", a_c.drunkDebugNotifications);
        a_f("jailEncounters", a_c.jailEncounters);
        a_f("jailEventType", a_c.jailEventType);
        a_f("jailOutcome", a_c.jailOutcome);
        a_f("jailChance", a_c.jailChance);
        a_f("jailMaxGuards", a_c.jailMaxGuards);
        a_f("tavernEncounters", a_c.tavernEncounters);
        a_f("tavernEventType", a_c.tavernEventType);
        a_f("tavernOutcome", a_c.tavernOutcome);
        a_f("tavernChance", a_c.tavernChance);
        a_f("tavernAllowFemale", a_c.tavernAllowFemale);
        a_f("tavernAllowMale", a_c.tavernAllowMale);
        a_f("tavernGenderDefaulted", a_c.tavernGenderDefaulted);
        a_f("tavernExcludeFriends", a_c.tavernExcludeFriends);
    }

    bool PluginLoaded(std::string_view a_name)
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        return dh && (dh->LookupLoadedModByName(a_name) || dh->LookupLoadedLightModByName(a_name));
    }
}

namespace OE
{
    Config* Config::GetSingleton()
    {
        static Config singleton;
        return &singleton;
    }

    void Config::Detect()
    {
        hasPlugin     = PluginLoaded(Forms::kPlugin);
        hasOCreatures = PluginLoaded("OCreatures.esp");
        hasOMania     = GetModuleHandleW(L"OMania.dll") != nullptr;
        if (!hasPlugin) {
            logger::error("{} is not loaded; every encounter is off.", Forms::kPlugin);
        }
        logger::info("OCreatures {}.", hasOCreatures ? "found" : "not found");
    }

    bool Config::SurrenderActive() const
    {
        return hasPlugin && surrenderEnabled && OStimBridge::IsPresent();
    }
    bool Config::DrunkApproachesActive() const { return hasPlugin && drunkApproaches && AnimusLink::IsPresent(); }
    bool Config::JailEncountersActive() const { return hasPlugin && jailEncounters; }
    bool Config::TavernEncountersActive() const { return hasPlugin && tavernEncounters; }

    void Config::Load()
    {
        std::ifstream in(kPath);
        if (!in) {
            return;
        }
        try {
            const json j = json::parse(in);
            ForEach(*this, [&j](const char* a_name, auto& a_value) {
                a_value = j.value(a_name, a_value);
            });
        } catch (const std::exception& e) {
            logger::error("Settings: {} in {}; using defaults.", e.what(), kPath.string());
        }
    }

    void Config::Save() const
    {
        json j;
        ForEach(*this, [&j](const char* a_name, const auto& a_value) { j[a_name] = a_value; });
        std::ofstream out(kPath);
        out << j.dump(2);
        if (!out) {
            logger::error("Settings: could not write {}.", kPath.string());
        }
    }
}
