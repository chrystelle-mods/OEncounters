#pragma once

namespace OE
{
    struct Config
    {
        static Config* GetSingleton();

        bool operator==(const Config&) const = default;

        void Load();  // kDataLoaded
        void Save() const;
        void SaveIfChanged() const;
        void Detect();

        // --- what is installed ---
        bool hasPlugin     = false;  // OEncounters.esp
        bool hasOCreatures = false;

        [[nodiscard]] bool SurrenderActive() const;
        [[nodiscard]] bool DrunkApproachesActive() const;
        [[nodiscard]] bool JailEncountersActive() const;
        [[nodiscard]] bool TavernEncountersActive() const;
        [[nodiscard]] bool SeductionActive() const;
        [[nodiscard]] bool AdmirersActive() const;
        [[nodiscard]] bool SpouseActive() const;
        [[nodiscard]] bool OffscreenActive() const;

        // --- seduction ---  difficulty: 0 easy, 1 normal, 2 hard, 3 very hard
        bool seductionEnabled    = false;
        bool seductionTalkLine   = true;  // a flirty line in Animus's "Let's talk..."
        bool seductionTyped      = true;  // the AI judges whether typed and spoken lines are flirting
        int  seductionDifficulty = 1;
        int  seductionDays       = 1;  // game days after a no before they are interested again

        // --- admirers ---
        bool admirerEnabled          = false;
        int  admirerDays             = 3;  // game days between approaches; followers keep their own count
        int  admirerForceChance      = 0;  // an admirer who hears no does not take it
        bool admirerResistRoll       = true;
        int  admirerResistDifficulty = 10;

        // --- off-screen couples ---
        bool offscreenEnabled = false;
        int  offscreenDays    = 2;  // game days between polls, 1-5

        // --- spouse ---
        bool spouseEnabled    = false;
        int  spouseDays       = 1;   // game days before the same spouse asks again
        int  spouseRejectMood = 10;  // how far a no lowers the spouse's mood (Animus)

        // --- SkyrimNet: lines spoken while a scene runs ---
        bool sceneLines     = true;
        int  sceneLinesGap  = 60;  // seconds between two lines, give or take a quarter
        bool linesJail      = true;
        bool linesSurrender = true;
        bool linesInn       = false;
        bool linesSeduction = false;
        bool linesAdmirer   = false;
        bool linesSpouse    = false;
        bool linesDrunk     = false;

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

        // --- jail ---  event type: 0 not aggressive, 1 aggressive
        bool jailEncounters = false;
        int  jailEventType  = 0;
        int  jailChance     = 50;
        int  jailMaxGuards  = 4;

        // --- tavern ---
        bool tavernEncounters      = false;
        int  tavernEventType       = 0;
        int  tavernChance          = 25;
        bool tavernAllowFemale     = true;
        bool tavernAllowMale       = true;
        bool tavernGenderDefaulted = false;
        bool tavernExcludeFriends  = true;
    };
}
