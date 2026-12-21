#include "UI.h"

#include "Config.h"
#include "SkyrimNetLink.h"
#include "StressFear.h"

#include <filesystem>

#include "SKSEMenuFramework.h"

namespace ImGui = ImGuiMCP;

namespace
{
    using OE::Config;

    struct KeyMap { ImGui::ImGuiKey key; int sc; };
    constexpr KeyMap kKeyMap[] = {
        { ImGui::ImGuiKey_Escape, 0x01 },
        { ImGui::ImGuiKey_1, 0x02 }, { ImGui::ImGuiKey_2, 0x03 }, { ImGui::ImGuiKey_3, 0x04 },
        { ImGui::ImGuiKey_4, 0x05 }, { ImGui::ImGuiKey_5, 0x06 }, { ImGui::ImGuiKey_6, 0x07 },
        { ImGui::ImGuiKey_7, 0x08 }, { ImGui::ImGuiKey_8, 0x09 }, { ImGui::ImGuiKey_9, 0x0A },
        { ImGui::ImGuiKey_0, 0x0B }, { ImGui::ImGuiKey_Minus, 0x0C }, { ImGui::ImGuiKey_Equal, 0x0D },
        { ImGui::ImGuiKey_Backspace, 0x0E }, { ImGui::ImGuiKey_Tab, 0x0F },
        { ImGui::ImGuiKey_Q, 0x10 }, { ImGui::ImGuiKey_W, 0x11 }, { ImGui::ImGuiKey_E, 0x12 },
        { ImGui::ImGuiKey_R, 0x13 }, { ImGui::ImGuiKey_T, 0x14 }, { ImGui::ImGuiKey_Y, 0x15 },
        { ImGui::ImGuiKey_U, 0x16 }, { ImGui::ImGuiKey_I, 0x17 }, { ImGui::ImGuiKey_O, 0x18 },
        { ImGui::ImGuiKey_P, 0x19 }, { ImGui::ImGuiKey_LeftBracket, 0x1A }, { ImGui::ImGuiKey_RightBracket, 0x1B },
        { ImGui::ImGuiKey_Enter, 0x1C }, { ImGui::ImGuiKey_LeftCtrl, 0x1D },
        { ImGui::ImGuiKey_A, 0x1E }, { ImGui::ImGuiKey_S, 0x1F }, { ImGui::ImGuiKey_D, 0x20 },
        { ImGui::ImGuiKey_F, 0x21 }, { ImGui::ImGuiKey_G, 0x22 }, { ImGui::ImGuiKey_H, 0x23 },
        { ImGui::ImGuiKey_J, 0x24 }, { ImGui::ImGuiKey_K, 0x25 }, { ImGui::ImGuiKey_L, 0x26 },
        { ImGui::ImGuiKey_Semicolon, 0x27 }, { ImGui::ImGuiKey_Apostrophe, 0x28 }, { ImGui::ImGuiKey_GraveAccent, 0x29 },
        { ImGui::ImGuiKey_LeftShift, 0x2A }, { ImGui::ImGuiKey_Backslash, 0x2B },
        { ImGui::ImGuiKey_Z, 0x2C }, { ImGui::ImGuiKey_X, 0x2D }, { ImGui::ImGuiKey_C, 0x2E },
        { ImGui::ImGuiKey_V, 0x2F }, { ImGui::ImGuiKey_B, 0x30 }, { ImGui::ImGuiKey_N, 0x31 },
        { ImGui::ImGuiKey_M, 0x32 }, { ImGui::ImGuiKey_Comma, 0x33 }, { ImGui::ImGuiKey_Period, 0x34 },
        { ImGui::ImGuiKey_Slash, 0x35 }, { ImGui::ImGuiKey_RightShift, 0x36 }, { ImGui::ImGuiKey_KeypadMultiply, 0x37 },
        { ImGui::ImGuiKey_LeftAlt, 0x38 }, { ImGui::ImGuiKey_Space, 0x39 }, { ImGui::ImGuiKey_CapsLock, 0x3A },
        { ImGui::ImGuiKey_F1, 0x3B }, { ImGui::ImGuiKey_F2, 0x3C }, { ImGui::ImGuiKey_F3, 0x3D },
        { ImGui::ImGuiKey_F4, 0x3E }, { ImGui::ImGuiKey_F5, 0x3F }, { ImGui::ImGuiKey_F6, 0x40 },
        { ImGui::ImGuiKey_F7, 0x41 }, { ImGui::ImGuiKey_F8, 0x42 }, { ImGui::ImGuiKey_F9, 0x43 },
        { ImGui::ImGuiKey_F10, 0x44 }, { ImGui::ImGuiKey_NumLock, 0x45 }, { ImGui::ImGuiKey_ScrollLock, 0x46 },
        { ImGui::ImGuiKey_Keypad7, 0x47 }, { ImGui::ImGuiKey_Keypad8, 0x48 }, { ImGui::ImGuiKey_Keypad9, 0x49 },
        { ImGui::ImGuiKey_KeypadSubtract, 0x4A }, { ImGui::ImGuiKey_Keypad4, 0x4B }, { ImGui::ImGuiKey_Keypad5, 0x4C },
        { ImGui::ImGuiKey_Keypad6, 0x4D }, { ImGui::ImGuiKey_KeypadAdd, 0x4E }, { ImGui::ImGuiKey_Keypad1, 0x4F },
        { ImGui::ImGuiKey_Keypad2, 0x50 }, { ImGui::ImGuiKey_Keypad3, 0x51 }, { ImGui::ImGuiKey_Keypad0, 0x52 },
        { ImGui::ImGuiKey_KeypadDecimal, 0x53 }, { ImGui::ImGuiKey_F11, 0x57 }, { ImGui::ImGuiKey_F12, 0x58 },
        { ImGui::ImGuiKey_KeypadEnter, 0x9C }, { ImGui::ImGuiKey_RightCtrl, 0x9D }, { ImGui::ImGuiKey_KeypadDivide, 0xB5 },
        { ImGui::ImGuiKey_PrintScreen, 0xB7 }, { ImGui::ImGuiKey_RightAlt, 0xB8 }, { ImGui::ImGuiKey_Pause, 0xC5 },
        { ImGui::ImGuiKey_Home, 0xC7 }, { ImGui::ImGuiKey_UpArrow, 0xC8 }, { ImGui::ImGuiKey_PageUp, 0xC9 },
        { ImGui::ImGuiKey_LeftArrow, 0xCB }, { ImGui::ImGuiKey_RightArrow, 0xCD }, { ImGui::ImGuiKey_End, 0xCF },
        { ImGui::ImGuiKey_DownArrow, 0xD0 }, { ImGui::ImGuiKey_PageDown, 0xD1 }, { ImGui::ImGuiKey_Insert, 0xD2 },
        { ImGui::ImGuiKey_Delete, 0xD3 }, { ImGui::ImGuiKey_LeftSuper, 0xDB }, { ImGui::ImGuiKey_RightSuper, 0xDC },
        { ImGui::ImGuiKey_Menu, 0xDD },
    };

    int* g_captureTarget = nullptr;   // which keybind is currently listening (points into Config)

    // Display name for a stored scancode (via its ImGuiKey), or a fallback.
    const char* ScancodeName(int a_sc)
    {
        if (a_sc < 0) { return "[unbound]"; }
        for (const auto& km : kKeyMap) {
            if (km.sc == a_sc) { return ImGui::GetKeyName(km.key); }
        }
        return "[unknown]";
    }

    // One "label: [key] Clear" row. Click the key button to capture the next key press. Esc cancels,
    // Del clears (so Esc/Del themselves can't be bound). Stores the DirectInput scancode into a_sc.
    void KeyBindRow(const char* a_label, int& a_sc)
    {
        const bool capturing = (g_captureTarget == &a_sc);

        char btn[96];
        std::snprintf(btn, sizeof(btn), "%s##kbbtn_%s",
                      capturing ? "[press a key...]" : ScancodeName(a_sc), a_label);
        if (ImGui::Button(btn)) { g_captureTarget = capturing ? nullptr : &a_sc; }

        ImGui::SameLine();
        char clr[96];
        std::snprintf(clr, sizeof(clr), "Clear##kbclr_%s", a_label);
        if (ImGui::SmallButton(clr)) {
            a_sc = -1;
            if (capturing) { g_captureTarget = nullptr; }
        }

        ImGui::SameLine();
        ImGui::Text("%s", a_label);

        if (capturing) {
            if (ImGui::IsKeyPressed(ImGui::ImGuiKey_Escape, false)) {
                g_captureTarget = nullptr;
            } else if (ImGui::IsKeyPressed(ImGui::ImGuiKey_Delete, false)) {
                a_sc = -1;
                g_captureTarget = nullptr;
            } else {
                for (const auto& km : kKeyMap) {
                    if (ImGui::IsKeyPressed(km.key, false)) {
                        a_sc = km.sc;
                        g_captureTarget = nullptr;
                        break;
                    }
                }
            }
        }
    }

    void Tooltip(const char* a_text)
    {
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", a_text);
        }
    }

    const char* const kEventTypes = "Not aggressive\0Aggressive\0";

    void AutoSave(const Config* a_cfg)
    {
        if (!ImGui::IsAnyItemActive()) {  // not on every step of a slider drag
            a_cfg->SaveIfChanged();
        }
    }

    void DruggedDuration(Config* a_cfg)
    {
        ImGui::SeparatorText("Drugged");
        ImGui::SliderInt("Drugged duration (sec)", &a_cfg->druggedSeconds, 0, 600);
    }

    void __stdcall RenderSeduction()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable seduction", &cfg->seductionEnabled);
        Tooltip("Flirt with anyone. They answer first, and if you win them over they may give in; you then accept or decline. "
                "Needs at least one of the two ways to flirt below.");
        if (cfg->seductionEnabled) {
            ImGui::Checkbox("Add a flirty line to \"Let's talk...\"", &cfg->seductionTalkLine);
            Tooltip("Needs Dialogue Choices, on Animus's SkyrimNet page. The line is written in the same AI request as the other "
                    "choices, so it adds no extra call.");
            ImGui::Checkbox("Recognize flirting in what you type or say", &cfg->seductionTyped);
            Tooltip("Makes an extra AI call for each line you type or say to someone you could seduce, to judge whether it is "
                    "flirting. The calls stop once you have flirted, until the conversation is over.");
            ImGui::Combo("Difficulty", &cfg->seductionDifficulty, "Easy\0Normal\0Hard\0Very hard\0");
            Tooltip("How hard people are to win over. How attracted they are to you makes it easier or harder.");
            ImGui::SliderInt("Days before they are interested again", &cfg->seductionDays, 0, 14);
            Tooltip("Game days after someone turns you down.");
        }
        AutoSave(cfg);
    }

    void __stdcall RenderAdmirers()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable admirers", &cfg->admirerEnabled);
        Tooltip("People drawn to you come over and proposition you. You answer in the dialogue menu: go along with it, say no, "
                "or change the subject. With Dialogue Choices off on Animus's SkyrimNet page, you accept or decline in a box "
                "instead. An answer you type or say takes one extra AI call, to judge what you meant.");
        if (cfg->admirerEnabled) {
            ImGui::SliderInt("Days between approaches", &cfg->admirerDays, 1, 14);
            Tooltip("Game days. Twice as long until you are known as the Dragonborn. Followers keep their own count.");
            ImGui::SliderInt("Chance to not take no for an answer", &cfg->admirerForceChance, 0, 100, "%d%%");
            Tooltip("Only after a clear no. Changing the subject or not answering never counts as one.");
            if (cfg->admirerForceChance > 0) {
                ImGui::Checkbox("Allow resist roll", &cfg->admirerResistRoll);
                if (cfg->admirerResistRoll) {
                    ImGui::SliderInt("Resist difficulty", &cfg->admirerResistDifficulty, 1, 20, "d20 %d+");
                    Tooltip("The d20 roll needed to break free.");
                }
            }
        }
        AutoSave(cfg);
    }

    void __stdcall RenderSpouse()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable spouse encounters", &cfg->spouseEnabled);
        Tooltip("At home or at an inn, your spouse may come to you wanting to make love, the likelier the longer it has been. You "
                "answer as you would an admirer, in the dialogue menu or a box, and a no is always accepted. An answer you type "
                "or say takes one extra AI call, to judge what you meant.");
        if (cfg->spouseEnabled) {
            ImGui::SliderInt("Days before a spouse asks again", &cfg->spouseDays, 0, 14);
            ImGui::SliderInt("Mood drop from a no", &cfg->spouseRejectMood, 0, 50);
        }
        AutoSave(cfg);
    }

    void __stdcall RenderOffscreen()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable offscreen couples", &cfg->offscreenEnabled);
        Tooltip("Married and courting couples elsewhere in Skyrim spend nights together, so pregnancy mods can give them children.");
        if (cfg->offscreenEnabled) {
            ImGui::SliderInt("Days between checks", &cfg->offscreenDays, 1, 5);
            Tooltip("Game days. Each check, every couple's mood decides whether they were together.");
        }
        AutoSave(cfg);
    }

    void __stdcall RenderSurrender()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable surrender", &cfg->surrenderEnabled);
        if (cfg->surrenderEnabled) {
            KeyBindRow("Surrender key", cfg->surrenderKey);
            ImGui::Checkbox("Enable surrender to males", &cfg->surrenderMales);
            ImGui::Checkbox("Enable surrender to females", &cfg->surrenderFemales);
            if (cfg->hasOCreatures) {
                ImGui::Checkbox("Enable surrender to creatures", &cfg->surrenderCreatures);
            }
            if (cfg->surrenderMales || cfg->surrenderFemales) {
                ImGui::SliderInt("Chance of Being Drugged", &cfg->surrenderDruggedChance, 0, 100, "%d%%");
                ImGui::SliderInt("Chance of Being Robbed", &cfg->surrenderRobbedChance, 0, 100, "%d%%");
            }
            if (OE::StressFear::Available()) {
                ImGui::SliderInt("Stress from Surrender", &cfg->surrenderStress, 0, 100);
            }
            DruggedDuration(cfg);
        }
        AutoSave(cfg);
    }

    void __stdcall RenderDrunk()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable drunken encounters", &cfg->drunkApproaches);
        Tooltip("While drunk, nearby NPCs may walk up to share a drink or proposition you.");
        if (cfg->drunkApproaches) {
            const bool sn = OE::SkyrimNet::ActionsActive();
            if (sn) {
                ImGui::TextWrapped("The chances below are where it starts: the drunker you are, the higher they get. Every drink you "
                                   "accept may lead to something more. An answer you type or say takes one extra AI call, to judge "
                                   "what you meant.");
            }
            ImGui::SliderInt("Approach chance", &cfg->drunkApproachChance, 0, 100, "%d%%");
            ImGui::SliderInt("Time between approaches (sec)", &cfg->drunkApproachTimeout, 0, 300);
            ImGui::SliderInt("Chance to ask for sex", &cfg->drunkAskSexChance, 0, 100, "%d%%");
            if (sn) {
                Tooltip("Only people with real interest in you ask.");
            }
            ImGui::Checkbox("Allow female", &cfg->drunkAllowFemale);
            ImGui::Checkbox("Allow male", &cfg->drunkAllowMale);
            ImGui::Checkbox("Allow followers", &cfg->drunkAllowFollowers);
            ImGui::Checkbox("No repeat offenders", &cfg->drunkNoRepeatOffenders);
            Tooltip("Each NPC approaches at most once until you sober up.");
            ImGui::Checkbox("Allow assault", &cfg->drunkAllowAssault);
            Tooltip("Only when you are very drunk.");
            if (cfg->drunkAllowAssault) {
                ImGui::SliderInt("Assault chance", &cfg->drunkAssaultChance, 0, 100, "%d%%");
                if (sn) {
                    Tooltip("Only people whose personality allows it, and who want you.");
                }
                ImGui::Checkbox("Allow resist roll", &cfg->drunkResistRoll);
                if (cfg->drunkResistRoll) {
                    ImGui::SliderInt("Resist difficulty", &cfg->drunkResistDifficulty, 1, 20, "d20 %d+");
                    Tooltip("The d20 roll needed to break free while just drunk. The drunker you are, the higher it climbs.");
                }
            }
            ImGui::Checkbox("Debug notifications", &cfg->drunkDebugNotifications);
            DruggedDuration(cfg);
        }
        AutoSave(cfg);
    }

    void __stdcall RenderJails()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable encounters after being sent to jail", &cfg->jailEncounters);
        if (cfg->jailEncounters) {
            ImGui::Combo("Event Type", &cfg->jailEventType, kEventTypes);
            ImGui::SliderInt("Chance", &cfg->jailChance, 0, 100, "%d%%");
            ImGui::SliderInt("Max Guards", &cfg->jailMaxGuards, 1, 4);
        }
        AutoSave(cfg);
    }

    void __stdcall RenderSkyrimNet()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("NPCs speak during scenes", &cfg->sceneLines);
        Tooltip("Now and then they say something while the scene runs. Only spoken: you are never asked anything. Each line takes one "
                "AI call. What they say before a scene is not affected.");
        if (cfg->sceneLines) {
            ImGui::SliderInt("Time between lines (sec)", &cfg->sceneLinesGap, 30, 300);
            Tooltip("Varies a little. A line is skipped when someone is already speaking.");
            ImGui::SeparatorText("Encounters");
            ImGui::Checkbox("Jails", &cfg->linesJail);
            ImGui::Checkbox("Surrender", &cfg->linesSurrender);
            ImGui::Checkbox("Inns", &cfg->linesInn);
            ImGui::Checkbox("Seduction", &cfg->linesSeduction);
            ImGui::Checkbox("Admirers", &cfg->linesAdmirer);
            ImGui::Checkbox("Spouse", &cfg->linesSpouse);
            ImGui::Checkbox("Drunk", &cfg->linesDrunk);
        }
        AutoSave(cfg);
    }

    void __stdcall RenderInns()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable encounters when sleeping in an inn", &cfg->tavernEncounters);
        if (cfg->tavernEncounters) {
            ImGui::Combo("Event Type", &cfg->tavernEventType, kEventTypes);
            ImGui::SliderInt("Chance", &cfg->tavernChance, 0, 100, "%d%%");
            if (OE::SkyrimNet::Connected()) {
                Tooltip("The chance that someone comes while you sleep. Of the people nearby, the one most interested in you does.");
            }
            ImGui::Checkbox("Allow female", &cfg->tavernAllowFemale);
            ImGui::Checkbox("Allow male", &cfg->tavernAllowMale);
            ImGui::Checkbox("Exclude friends", &cfg->tavernExcludeFriends);
        }
        AutoSave(cfg);
    }
}

namespace OE::UI
{
    void Register()
    {
        if (!SKSEMenuFramework::IsInstalled()) {
            logger::info("SKSE Menu Framework not installed; no settings page.");
            return;
        }
        SKSEMenuFramework::SetSection("OEncounters");
        if (SkyrimNet::ActionsActive()) {
            SKSEMenuFramework::AddSectionItem("Seduction", RenderSeduction);
            SKSEMenuFramework::AddSectionItem("Admirers", RenderAdmirers);
            SKSEMenuFramework::AddSectionItem("Spouse", RenderSpouse);
        }
        SKSEMenuFramework::AddSectionItem("Drunk", RenderDrunk);
        SKSEMenuFramework::AddSectionItem("Jails", RenderJails);
        SKSEMenuFramework::AddSectionItem("Inns", RenderInns);
        SKSEMenuFramework::AddSectionItem("Surrender", RenderSurrender);
        SKSEMenuFramework::AddSectionItem("Offscreen", RenderOffscreen);
        if (SkyrimNet::Connected()) {
            SKSEMenuFramework::AddSectionItem("SkyrimNet", RenderSkyrimNet);
        }
    }

    bool IsBlockingWindowOpen()
    {
        return SKSEMenuFramework::IsInstalled() && SKSEMenuFramework::IsAnyBlockingWindowOpened();
    }
}
