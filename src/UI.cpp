#include "UI.h"

#include "AnimusLink.h"
#include "Config.h"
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

    const char* const kEventTypes = "Not aggressive\0Aggressive\0Either\0";
    const char* const kOutcomes   = "Fade-to-black and notification\0OStim animation\0";

    void Surrender(Config* a_cfg)
    {
        ImGui::SeparatorText("Surrender");
        KeyBindRow("Surrender key", a_cfg->surrenderKey);
        ImGui::Checkbox("Enable surrender to males", &a_cfg->surrenderMales);
        ImGui::Checkbox("Enable surrender to females", &a_cfg->surrenderFemales);
        if (a_cfg->hasOCreatures) {
            ImGui::Checkbox("Enable surrender to creatures", &a_cfg->surrenderCreatures);
        }
        if (a_cfg->surrenderMales || a_cfg->surrenderFemales) {
            ImGui::SliderInt("Chance of Being Drugged", &a_cfg->surrenderDruggedChance, 0, 100, "%d%%");
            ImGui::SliderInt("Chance of Being Robbed", &a_cfg->surrenderRobbedChance, 0, 100, "%d%%");
        }
        if (OE::StressFear::Available()) {
            ImGui::SliderInt("Stress from Surrender", &a_cfg->surrenderStress, 0, 100);
        }
    }

    void Drunk(Config* a_cfg)
    {
        ImGui::SeparatorText("Drunkenness");
        if (!OE::AnimusLink::IsPresent()) {
            ImGui::TextWrapped("Drunk approaches need Animus, which is not installed.");
        }
        ImGui::SliderInt("Approach Chance", &a_cfg->drunkApproachChance, 0, 100, "%d%%");
        ImGui::SliderInt("Time Between Approaches (sec)", &a_cfg->drunkApproachTimeout, 0, 300);
        ImGui::SliderInt("Chance to Ask for Sex", &a_cfg->drunkAskSexChance, 0, 100, "%d%%");
        ImGui::Checkbox("Allow female##drunk", &a_cfg->drunkAllowFemale);
        ImGui::Checkbox("Allow male##drunk", &a_cfg->drunkAllowMale);
        ImGui::Checkbox("Allow followers", &a_cfg->drunkAllowFollowers);
        ImGui::Checkbox("No Repeat Offenders", &a_cfg->drunkNoRepeatOffenders);
        Tooltip("Each NPC approaches at most once until you sober up.");
        ImGui::Checkbox("Allow Assault", &a_cfg->drunkAllowAssault);
        Tooltip("Only when you are very drunk.");
        if (a_cfg->drunkAllowAssault) {
            ImGui::SliderInt("Assault Chance", &a_cfg->drunkAssaultChance, 0, 100, "%d%%");
            ImGui::Checkbox("Allow Resist Roll", &a_cfg->drunkResistRoll);
            if (a_cfg->drunkResistRoll) {
                ImGui::SliderInt("Resist Difficulty", &a_cfg->drunkResistDifficulty, 1, 20, "d20 %d+");
                Tooltip("The d20 roll needed to break free while just drunk. The drunker you are, the higher it climbs.");
            }
        }
        ImGui::Checkbox("Debug notifications", &a_cfg->drunkDebugNotifications);
    }

    void Jail(Config* a_cfg)
    {
        ImGui::SeparatorText("Jail");
        ImGui::Combo("Event Type##jail", &a_cfg->jailEventType, kEventTypes);
        ImGui::Combo("Event Outcome##jail", &a_cfg->jailOutcome, kOutcomes);
        ImGui::SliderInt("Chance##jail", &a_cfg->jailChance, 0, 100, "%d%%");
        ImGui::SliderInt("Max Guards", &a_cfg->jailMaxGuards, 1, 4);
    }

    void Tavern(Config* a_cfg)
    {
        ImGui::SeparatorText("Tavern");
        ImGui::Combo("Event Type##tavern", &a_cfg->tavernEventType, kEventTypes);
        ImGui::Combo("Event Outcome##tavern", &a_cfg->tavernOutcome, kOutcomes);
        ImGui::SliderInt("Chance##tavern", &a_cfg->tavernChance, 0, 100, "%d%%");
        ImGui::Checkbox("Allow female##tavern", &a_cfg->tavernAllowFemale);
        ImGui::Checkbox("Allow male##tavern", &a_cfg->tavernAllowMale);
        ImGui::Checkbox("Exclude friends", &a_cfg->tavernExcludeFriends);
    }

    void __stdcall RenderEncounters()
    {
        auto* cfg = Config::GetSingleton();
        ImGui::Checkbox("Enable surrender", &cfg->surrenderEnabled);
        ImGui::Checkbox("Enable drunken encounters", &cfg->drunkApproaches);
        Tooltip("While drunk, nearby NPCs may walk up to share a drink or proposition you.");
        ImGui::Checkbox("Enable encounters after being sent to jail", &cfg->jailEncounters);
        ImGui::Checkbox("Enable encounters when sleeping in a tavern", &cfg->tavernEncounters);

        if (cfg->surrenderEnabled) {
            Surrender(cfg);
        }
        if (cfg->drunkApproaches) {
            Drunk(cfg);
        }
        if (cfg->jailEncounters) {
            Jail(cfg);
        }
        if (cfg->tavernEncounters) {
            Tavern(cfg);
        }
        if (cfg->surrenderEnabled || cfg->drunkApproaches) {
            ImGui::SeparatorText("Drugged");
            ImGui::SliderInt("Drugged Duration (sec)", &cfg->druggedSeconds, 0, 600);
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Save Settings")) {
            cfg->Save();
        }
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
        SKSEMenuFramework::AddSectionItem("Encounters", RenderEncounters);
    }

    bool IsBlockingWindowOpen()
    {
        return SKSEMenuFramework::IsInstalled() && SKSEMenuFramework::IsAnyBlockingWindowOpened();
    }
}
