#include "Hooks.h"

#include "Calm.h"
#include "Courtship.h"
#include "Offscreen.h"
#include "PregnancyMods.h"
#include "Drugged.h"
#include "DrunkApproach.h"
#include "HubIdle.h"
#include "JailTavern.h"
#include "OStimBridge.h"
#include "SkyrimNetLink.h"
#include "Surrender.h"

namespace
{
    // The main loop's per-frame call site (also used by OAR and Animus; each chains the previous one). Keeps
    // running during OStim scenes, sleep and wait, unlike the player's own update.
    struct FrameHook
    {
        static void thunk()
        {
            static REL::Relocation<float*> delta{ REL::VariantID(523660, 410199, 0x30C3A08) };
            func();
            auto* ui = RE::UI::GetSingleton();
            if (!ui || ui->GameIsPaused() || !RE::PlayerCharacter::GetSingleton()) {
                return;
            }
            OE::Calm::Tick(*delta);
            OE::Surrender::Tick(*delta);
            OE::OStimBridge::Tick(*delta);
            OE::JailTavern::Tick(*delta);
            OE::DrunkApproach::Tick(*delta);
            OE::HubIdle::Tick(*delta);
            static float slow = 0.0f;
            if ((slow += *delta) > 0.5f) {
                slow = 0.0f;
                OE::Drugged::Tick();
                OE::SkyrimNet::Tick();
                OE::Courtship::Tick();
                OE::Offscreen::Tick();
                OE::PregnancyMods::Tick();
            }
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
}

void OE::Hooks::Install()
{
    SKSE::AllocTrampoline(64);
    REL::Relocation<std::uintptr_t> update{ REL::VariantID(35565, 36564, 0x5BAB10) };
    FrameHook::func = SKSE::GetTrampoline().write_call<5>(
        update.address() + REL::VariantOffset(0x748, 0xC26, 0x7EE).offset(), FrameHook::thunk);
    Calm::InstallHooks();
    JailTavern::InstallHook();
}
