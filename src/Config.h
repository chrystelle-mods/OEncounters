#pragma once

namespace OE
{
    struct Config
    {
        static Config* GetSingleton();

        void Load();  // kDataLoaded
        void Save() const;
        void Detect();

        // --- what is installed ---
        bool hasPlugin     = false;  // OEncounters.esp
        bool hasOCreatures = false;
        bool hasOMania     = false;

        [[nodiscard]] bool SurrenderActive() const;
        [[nodiscard]] bool DrunkApproachesActive() const;
        [[nodiscard]] bool JailEncountersActive() const;
        [[nodiscard]] bool TavernEncountersActive() const;

        // --- surrender ---
        bool surrenderEnabled       = false;
        int  surrenderKey           = 0x2F;  // V (DirectInput scancode, -1 unbound)
        bool surrenderMales         = false;
        bool surrenderFemales       = false;
        bool surrenderCreatures     = false;
        int  surrenderDruggedChance = 0;
        int  surrenderRobbedChance  = 0;
        int  surrenderStress        = 25;
        int  druggedSeconds         = 300;  // also used when a drunk approacher drugs the player

        // --- drunk approaches ---
        bool drunkApproaches         = false;
        bool drunkAllowFemale        = true;
        bool drunkAllowMale          = true;
        bool drunkGenderDefaulted    = false;  // the player's own sex is switched off once, on the first load
        bool drunkAllowFollowers     = true;
        bool drunkNoRepeatOffenders  = true;
        int  drunkApproachChance     = 75;
        int  drunkApproachTimeout    = 20;  // real seconds between approaches
        int  drunkAskSexChance       = 35;
        bool drunkAllowAssault       = false;
        int  drunkAssaultChance      = 20;
        bool drunkResistRoll         = true;
        int  drunkResistDifficulty   = 10;  // d20 target while just drunk
        bool drunkDebugNotifications = false;

        // --- jail ---  event type: 0 not aggressive, 1 aggressive, 2 either; outcome: 0 fade, 1 OStim
        bool jailEncounters = false;
        int  jailEventType  = 2;
        int  jailOutcome    = 0;
        int  jailChance     = 50;
        int  jailMaxGuards  = 4;

        // --- tavern ---
        bool tavernEncounters      = false;
        int  tavernEventType       = 2;
        int  tavernOutcome         = 0;
        int  tavernChance          = 25;
        bool tavernAllowFemale     = true;
        bool tavernAllowMale       = true;
        bool tavernGenderDefaulted = false;
        bool tavernExcludeFriends  = true;
    };
}
