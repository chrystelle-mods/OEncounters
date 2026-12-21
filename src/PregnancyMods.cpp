#include "PregnancyMods.h"

#include "Script.h"

#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace OE::PregnancyMods
{
    namespace
    {
        constexpr auto kFertilityMode = "Fertility Mode.esm"sv;
        constexpr auto kBeeingFemale  = "BeeingFemale.esm"sv;
        constexpr auto kSGO           = "SGO4IF.esp"sv;

        std::deque<std::pair<RE::FormID, RE::FormID>> g_queue;

        template <class T>
        T* Find(RE::FormID a_local, std::string_view a_plugin)
        {
            auto* dh = RE::TESDataHandler::GetSingleton();
            return dh ? dh->LookupForm<T>(a_local, a_plugin) : nullptr;
        }

        RE::BSScript::Internal::VirtualMachine* VM() { return RE::BSScript::Internal::VirtualMachine::GetSingleton(); }

        RE::VMHandle Handle(RE::VMTypeID a_type, const void* a_object)
        {
            auto* policy = a_object && VM() ? VM()->GetObjectHandlePolicy() : nullptr;
            return policy ? policy->GetHandleForObject(a_type, a_object) : 0;
        }

        RE::VMHandle HandleOf(RE::TESQuest* a_quest) { return Handle(static_cast<RE::VMTypeID>(RE::TESQuest::FORMTYPE), a_quest); }

        RE::VMHandle HandleOf(RE::TESQuest* a_quest, std::uint32_t a_alias)
        {
            for (auto* alias : a_quest->aliases) {
                if (alias && alias->aliasID == a_alias) {
                    return Handle(RE::BGSRefAlias::VMTYPEID, alias);
                }
            }
            return 0;
        }

        // How many parameters the handler takes, or -1 if that script isn't there or doesn't have it.
        int Params(RE::VMHandle a_handle, const char* a_script, const char* a_function)
        {
            RE::BSTSmartPointer<RE::BSScript::Object> object;
            if (!a_handle || !VM()->FindBoundObject(a_handle, a_script, object) || !object) {
                return -1;
            }
            for (auto* type = object->GetTypeInfo(); type; type = type->GetParent()) {
                auto* funcs = type->GetMemberFuncIter();
                for (std::uint32_t i = 0; i < type->GetNumMemberFuncs(); ++i) {
                    if (funcs[i].func && _stricmp(funcs[i].func->GetName().c_str(), a_function) == 0) {
                        return static_cast<int>(funcs[i].func->GetParamCount());
                    }
                }
            }
            return -1;
        }

        template <class... Args>
        void Call(const char* a_mod, RE::VMHandle a_handle, const char* a_script, const char* a_function, Args... a_args)
        {
            if (Params(a_handle, a_script, a_function) != static_cast<int>(sizeof...(Args))) {
                logger::warn("Pregnancy mods: {} has no {} this build knows.", a_mod, a_function);
                return;
            }
            auto* args = RE::MakeFunctionArguments(std::move(a_args)...);
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            const bool sent = VM()->DispatchMethodCall(a_handle, a_script, a_function, args, callback);
            delete args;
            logger::info("Pregnancy mods: {} {}.", a_mod, sent ? "told" : "could not be told");
        }

        void TellOMania(RE::Actor* a_first, RE::Actor* a_second)
        {
            static const bool loaded = REX::W32::GetModuleHandleW(L"OMania.dll") != nullptr;
            if (loaded) {
                Script::Call("OMania", "NotifyOffscreenSex", std::vector<RE::Actor*>{ a_first, a_second }, static_cast<RE::Actor*>(nullptr));
                logger::info("Pregnancy mods: OMania told.");
            }
        }

        // The three versions share the plugin and quest but not the handler.
        void TellFertilityMode(RE::Actor* a_man, RE::Actor* a_woman)
        {
            auto* quest = Find<RE::TESQuest>(0xD62, kFertilityMode);
            if (!quest) {
                return;
            }
            auto* man   = static_cast<RE::TESForm*>(a_man);
            auto* woman = static_cast<RE::TESForm*>(a_woman);
            const std::string name = a_man->GetDisplayFullName();

            constexpr const char* kTweaks        = "_JSW_SUB_EventHandler";
            constexpr const char* kTweaksHandler = "FMAddSpermEvent";
            if (const auto handle = HandleOf(quest); Params(handle, kTweaks, kTweaksHandler) > 0) {
                return Call("Fertility Mode Fixes and Tweaks", handle, kTweaks, kTweaksHandler, woman, name, man);
            }
            constexpr const char* kScript  = "_JSW_BB_HandlerQuestAliasScript";
            constexpr const char* kHandler = "OnFertilityModeAddSperm";
            const auto            handle   = HandleOf(quest, 1);
            if (Params(handle, kScript, kHandler) == 3) {
                Call("Fertility Mode Reloaded", handle, kScript, kHandler, woman, name, man);
            } else {
                Call("Fertility Mode", handle, kScript, kHandler, woman, name);
            }
        }

        void TellBeeingFemale(RE::Actor* a_man, RE::Actor* a_woman)
        {
            if (auto* quest = Find<RE::TESQuest>(0xD62, kBeeingFemale)) {
                Call("Beeing Female", HandleOf(quest), "FWSystem", "onAddActorSperm", std::string("OEncounters"), a_woman, a_man);
            }
        }

        // SGO4IF's own scenes only count for women it lets produce gems; its event handler leaves that check to the caller.
        void TellSGO(RE::Actor* a_man, RE::Actor* a_woman)
        {
            auto* events     = Find<RE::TESQuest>(0x812, kSGO);
            auto* controller = Find<RE::TESQuest>(0x821, kSGO);
            auto* producers  = Find<RE::TESFaction>(0x871, kSGO);
            if (!events || !controller || !controller->IsRunning() || !producers || !a_woman->IsInFaction(producers)) {
                return;
            }
            // Any load size but -1 makes it work out the man's own.
            Call("SGO4IF", HandleOf(events, 0), "SGO4_ModEventHandler", "OnModEvent_Inseminate", static_cast<RE::TESForm*>(a_woman),
                 static_cast<RE::TESForm*>(a_man), 0.0f, std::int32_t{ -1 });
        }
    }

    void Report(RE::Actor* a_first, RE::Actor* a_second)
    {
        if (a_first && a_second) {
            g_queue.emplace_back(a_first->GetFormID(), a_second->GetFormID());
        }
    }

    void Tick()
    {
        if (g_queue.empty() || !VM()) {
            return;
        }
        const auto [firstID, secondID] = g_queue.front();
        g_queue.pop_front();
        auto* first  = RE::TESForm::LookupByID<RE::Actor>(firstID);
        auto* second = RE::TESForm::LookupByID<RE::Actor>(secondID);
        if (!first || !second || !first->GetActorBase() || !second->GetActorBase()) {
            return;
        }
        TellOMania(first, second);

        const bool firstFemale = first->GetActorBase()->IsFemale();
        if (firstFemale == second->GetActorBase()->IsFemale()) {
            return;
        }
        auto* woman = firstFemale ? first : second;
        auto* man   = firstFemale ? second : first;
        TellFertilityMode(man, woman);
        TellBeeingFemale(man, woman);
        TellSGO(man, woman);
    }

    void Revert() { g_queue.clear(); }
}
