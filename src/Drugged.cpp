#include "Drugged.h"

#include "AnimusLink.h"
#include "Config.h"
#include "Forms.h"
#include "Script.h"
#include "Strings.h"

namespace
{
    constexpr RE::FormID kDruggedImod     = 0x0E3CBC;  // Skyrim.esm dunSleepingTreeCampISMD
    constexpr RE::FormID kGold            = 0x00000F;

    bool g_imodOn = false;

    template <class T>
    T* Own(RE::FormID a_local)
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        return dh ? dh->LookupForm<T>(a_local, OE::Forms::kPlugin) : nullptr;
    }

    RE::TESImageSpaceModifier* Imod() { return RE::TESForm::LookupByID<RE::TESImageSpaceModifier>(kDruggedImod); }

    bool EffectActive()
    {
        auto* fx     = Own<RE::EffectSetting>(OE::Forms::DruggedFX);
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* target = player ? player->GetMagicTarget() : nullptr;
        auto* list   = fx && target ? target->GetActiveEffectList() : nullptr;
        if (!list) {
            return false;
        }
        for (auto* ae : *list) {
            if (ae && ae->GetBaseObject() == fx && !ae->flags.any(RE::ActiveEffect::Flag::kInactive)) {
                return true;
            }
        }
        return false;
    }

    // The effect's own imagespace field targets the caster's 3D, not the screen, so the blur is driven here.
    void SetImod(bool a_on)
    {
        if (auto* imod = Imod()) {
            RE::ImageSpaceModifierInstanceForm::Stop(imod);
            if (a_on) {
                RE::ImageSpaceModifierInstanceForm::Trigger(imod, 1.0f, nullptr);
            }
        }
        g_imodOn = a_on;
    }
}

namespace OE::Drugged
{
    void Apply()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return;
        }
        const int seconds = Config::GetSingleton()->druggedSeconds;
        auto*     spell   = Own<RE::SpellItem>(Forms::Drugged);
        if (seconds > 0 && spell && !spell->effects.empty() && spell->effects[0]) {
            spell->effects[0]->effectItem.duration = static_cast<std::uint32_t>(seconds);
            auto* fx = spell->effects[0]->baseEffect;
            Script::OnMain([player, spell, fx] {
                if (auto* target = player->GetMagicTarget()) {
                    if (auto* list = target->GetActiveEffectList()) {
                        for (auto* ae : *list) {
                            if (ae && ae->GetBaseObject() == fx) {
                                ae->Dispel(true);
                            }
                        }
                    }
                }
                if (auto* caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant)) {
                    caster->CastSpellImmediate(spell, false, player, 1.0f, false, 0.0f, player);
                }
                SetImod(true);
            });
        } else if (!spell) {
            logger::error("Drugged: spell {:X} missing from {}.", Forms::Drugged, Forms::kPlugin);
        }
        AnimusLink::NotifyUse("skooma", 0.5f);
        RE::SendHUDMessage::ShowHUDMessage(Strings::Get("$OEncounters_Drugged").c_str());
        logger::info("Player drugged ({}s).", seconds);
    }

    void RobGold()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* gold   = RE::TESForm::LookupByID<RE::TESObjectMISC>(kGold);
        if (!player || !gold) {
            return;
        }
        const std::int32_t count = player->GetItemCount(gold);
        if (count > 0) {
            player->RemoveItem(gold, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            RE::SendHUDMessage::ShowHUDMessage(Strings::Format("$OEncounters_Robbed", count).c_str());
            logger::info("Player robbed of {} gold.", count);
        }
    }

    void Tick()
    {
        if (g_imodOn && !EffectActive()) {
            SetImod(false);
        }
    }

    void OnLoad() { SetImod(EffectActive()); }
}
