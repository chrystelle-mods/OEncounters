#include "Courtship.h"

#include "AnimusLink.h"
#include "Children.h"
#include "Config.h"
#include "Script.h"
#include "SkyrimNetLink.h"
#include "Strings.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <random>
#include <unordered_map>
#include <unordered_set>

namespace OE::Courtship
{
    namespace
    {
        using Kind = DrunkApproach::Kind;
        using Want = DrunkApproach::Want;

        constexpr RE::FormID kMarriedFaction = 0x0C6472;  // Skyrim.esm PlayerMarriedFaction; MARAS keeps every spouse in it
        constexpr RE::FormID kPlayerFaction  = 0x000DB1;
        constexpr RE::FormID kPlayerHouse    = 0x0FC1A3;  // LocTypePlayerHouse
        constexpr RE::FormID kInn            = 0x01CB87;  // LocTypeInn
        constexpr RE::FormID kWayOfTheVoice  = 0x0242BA;  // MQ105
        constexpr float      kInterested     = 40.0f;     // Animus interest, 0-100; a friendly stranger is around 30
        constexpr float      kComeChance     = 0.5f;      // of their interest, as a percentage, each time one is looked for
        constexpr float      kSpouseInterest = 25.0f;     // a spouse has chosen the player already
        constexpr float      kSpousePleasure = 35.0f;     // mood, 50 neutral: not when angry, sad or grieving
        constexpr float      kSpouseStress   = 70.0f;
        constexpr float      kMissedDays     = 2.0f;      // each day since they could have come adds to the chance, up to this many
        constexpr auto       kLookEvery      = std::chrono::seconds(20);
        constexpr int        kMaxTries       = 2;         // how often the player can change the subject
        constexpr int        kMaxTriesDrunk  = 5;         // very drunk: they keep asking
        constexpr int        kSameAgain      = 75;        // percent: after a drink the same person goes on, not someone else
        constexpr auto       kSettle         = std::chrono::seconds(4);  // a drink sinks in, and the player may pass out
        constexpr float      kTurnedDownDays = 1.0f;
        constexpr float      kUnknownFactor  = 2.0f;      // admirers come half as often before the player is the Dragonborn

        std::mutex                     g_lock;
        std::unordered_map<RE::FormID, std::string> g_seducible;  // under g_lock: the line for each NPC's prompt

        float                                 g_lastAdmirer  = -1000.0f;  // game days
        float                                 g_lastFollower = -1000.0f;
        std::unordered_map<RE::FormID, float> g_until;        // game day before this NPC may come again
        std::unordered_map<RE::FormID, float> g_seduceUntil;  // game day before this NPC is interested again

        using Clock = std::chrono::steady_clock;

        constexpr auto kGiveInMin    = std::chrono::seconds(2);   // before the box, for a line whose audio hasn't started
        constexpr auto kGiveInSpeech = std::chrono::seconds(30);  // the longest wait for them to finish speaking
        constexpr auto kGiveInLimit  = std::chrono::seconds(45);
        constexpr auto kAcceptLimit  = std::chrono::seconds(5);   // for the player's controls to come back after the box

        // An NPC who is giving in to the player. Main thread.
        struct GivingIn
        {
            RE::FormID        npc      = 0;
            bool              asking   = false;
            bool              accepted = false;
            Clock::time_point since;
        };
        GivingIn g_giving;

        float Now()
        {
            const auto* cal = RE::Calendar::GetSingleton();
            return cal ? cal->GetCurrentGameTime() : 0.0f;
        }

        bool Chance(int a_pct)
        {
            static std::mt19937 rng{ std::random_device{}() };
            return a_pct > 0 && std::uniform_int_distribution<int>(1, 100)(rng) <= a_pct;
        }

        bool IsSpouse(RE::Actor* a_npc)
        {
            static auto* faction = RE::TESForm::LookupByID<RE::TESFaction>(kMarriedFaction);
            return faction && a_npc->IsInFaction(faction);
        }

        bool Dragonborn()
        {
            static auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(kWayOfTheVoice);
            return quest && quest->IsCompleted();
        }

        // A home the player owns, or an inn.
        bool PrivatePlace(RE::PlayerCharacter* a_player)
        {
            static auto* house = RE::TESForm::LookupByID<RE::BGSKeyword>(kPlayerHouse);
            static auto* inn   = RE::TESForm::LookupByID<RE::BGSKeyword>(kInn);
            if (auto* loc = a_player->GetCurrentLocation(); loc && ((house && loc->HasKeyword(house)) || (inn && loc->HasKeyword(inn)))) {
                return true;
            }
            auto* cell  = a_player->GetParentCell();
            auto* owner = cell ? cell->GetOwner() : nullptr;
            return owner && (owner == a_player->GetActorBase() || owner->GetFormID() == kPlayerFaction);
        }

        float Gap()
        {
            const float days = static_cast<float>(Config::GetSingleton()->admirerDays);
            return Dragonborn() ? days : days * kUnknownFactor;
        }

        bool Ready(RE::FormID a_id, float a_now, const std::unordered_map<RE::FormID, float>& a_map = g_until)
        {
            const auto it = a_map.find(a_id);
            return it == a_map.end() || a_now >= it->second;
        }

        void Hold(RE::FormID a_id, float a_until, std::unordered_map<RE::FormID, float>& a_map = g_until)
        {
            auto& until = a_map[a_id];
            until       = std::max(until, a_until);
        }

        std::string Name(RE::Actor* a_actor)
        {
            const char* n = a_actor ? a_actor->GetDisplayFullName() : nullptr;
            return n && n[0] ? n : "them";
        }

        std::string SeductionLine(RE::Actor* a_npc, RE::PlayerCharacter* a_player)
        {
            const std::string p = Name(a_player);
            std::string       out;
            switch (Config::GetSingleton()->seductionDifficulty) {
            case 0:
                out = "You are easily charmed: if " + p + " flirts with you and you are at all interested, a little warmth goes a long way.";
                break;
            case 2:
                out = "You are not easily seduced: it would take real charm from " + p + ", a connection between you, or a good reason.";
                break;
            case 3:
                out = "You are very hard to seduce: " + p + " would need a real bond with you, or a remarkable moment, before you would sleep with them.";
                break;
            default:
                out = "Whether " + p + " can seduce you depends on the moment, your mood and how they treat you; flirting can work if you like them.";
                break;
            }
            const float attraction = AnimusLink::Attraction(a_npc, a_player);
            if (attraction >= 70.0f) {
                out += " You find " + p + " very attractive, which makes it easier.";
            } else if (attraction <= 30.0f) {
                out += " You do not find " + p + " attractive, which makes it harder.";
            }
            return out;
        }

        // ---- an admirer, a spouse or a drunk approacher who has walked up ----

        enum class Step
        {
            kNone,
            kStart,      // about to ask
            kMenu,       // Animus has the question: the admirer speaks, then the menu opens
            kBeforeBox,  // the menu is off: they speak, then the yes/no box
            kBox,
            kWaiting,    // for something typed or spoken
            kReply,      // answered; they say something back, then g_visit.next
            kSettle,     // a drink was shared
        };

        enum class Next
        {
            kAsk,
            kScene,
            kAssault,
            kAfterDrink,
            kLeave
        };

        struct Visit
        {
            RE::FormID        npc   = 0;
            Kind              kind  = Kind::kAdmirer;
            Want              want  = Want::kSex;
            int               drinks = 0;  // shared so far in this visit
            Step              step  = Step::kNone;
            Next              next  = Next::kLeave;
            int               tries = 0;
            std::uint32_t     ask   = 0;  // tells a late answer from the current one
            Clock::time_point since;
        };
        Visit                   g_visit;  // main thread
        std::uint32_t           g_askSeq = 0;
        std::atomic<RE::FormID> g_awaits{ 0 };
        Clock::time_point       g_nextLook;

        constexpr auto kAskLimit     = std::chrono::seconds(30);
        constexpr auto kReplyLimit   = std::chrono::seconds(60);
        constexpr auto kSilenceLimit = std::chrono::seconds(60);  // no answer at all

        void SetStep(Step a_step, Clock::time_point a_since = Clock::now())
        {
            g_visit.step  = a_step;
            g_visit.since = a_since;
            g_awaits      = a_step == Step::kMenu || a_step == Step::kWaiting ? g_visit.npc : 0;
        }

        // The talk is over, whatever comes next. Animus's question with it.
        void EndVisitTalk(RE::Actor* a_npc)
        {
            g_visit  = {};
            g_awaits = 0;
            AnimusLink::EndTalk(a_npc);
        }

        void Leave(RE::Actor* a_npc, const char* a_why)
        {
            EndVisitTalk(a_npc);
            DrunkApproach::EndVisit(a_npc, a_why);
        }

        const char* Label() { return g_visit.kind == Kind::kSpouse ? "Spouse" : g_visit.kind == Kind::kDrunk ? "Drunk" : "Admirer"; }

        void StartScene(RE::Actor* a_npc)
        {
            logger::info("{}: the player said yes to {}.", Label(), Name(a_npc));
            EndVisitTalk(a_npc);
            DrunkApproach::ConsensualSex(a_npc);
        }

        // They speak as the lead-in begins.
        void Assault(RE::Actor* a_npc)
        {
            if (Children::AwakeNear(RE::PlayerCharacter::GetSingleton())) {
                Leave(a_npc, "a child is awake nearby");
                return;
            }
            const bool afterNo = g_visit.want != Want::kAssault;
            EndVisitTalk(a_npc);
            SkyrimNet::Forces(a_npc, afterNo);
            DrunkApproach::SNTurnedDown(a_npc, true);
        }

        void ReplyThen(Next a_next, Clock::time_point a_since)
        {
            g_visit.next = a_next;
            SetStep(Step::kReply, a_since);
        }

        // a_typed: they are already answering what the player said. a_boxed: nothing was said, so they have to be told.
        void Handle(RE::Actor* a_npc, Answer a_answer, Clock::time_point a_when, bool a_typed, bool a_boxed)
        {
            switch (a_answer) {
            case Answer::kYes:
                if (g_visit.want == Want::kDrink) {
                    logger::info("Drunk: the player has a drink with {}.", Name(a_npc));
                    ++g_visit.drinks;
                    DrunkApproach::SNShareDrink(a_npc);
                    ReplyThen(Next::kAfterDrink, a_when);
                } else if (a_typed) {
                    ReplyThen(Next::kScene, a_when);
                } else {
                    StartScene(a_npc);
                }
                break;
            case Answer::kNo: {
                const auto* cfg    = Config::GetSingleton();
                const bool  spouse = g_visit.kind == Kind::kSpouse;
                const bool  drink  = g_visit.want == Want::kDrink;
                const bool  force  = !drink && (g_visit.kind == Kind::kDrunk ? DrunkApproach::WontTakeNo(a_npc) :
                                                                                !spouse && Chance(cfg->admirerForceChance));
                logger::info("{}: the player said no to {}{}.", Label(), Name(a_npc), force ? ", who does not take it" : "");
                if (spouse) {
                    AnimusLink::LowerMood(a_npc, static_cast<float>(cfg->spouseRejectMood));
                }
                if (!drink) {
                    SkyrimNet::TurnedDown(a_npc, g_visit.kind, force);
                }
                if (force && !a_typed) {
                    Assault(a_npc);
                    break;
                }
                if (a_boxed) {
                    SkyrimNet::VisitorRefused(a_npc);
                }
                ReplyThen(force ? Next::kAssault : Next::kLeave, a_when);
                break;
            }
            case Answer::kNeutral: {
                const int  most = g_visit.kind == Kind::kDrunk && g_visit.want == Want::kSex && DrunkApproach::Level() >= 2 ? kMaxTriesDrunk :
                                                                                                                             kMaxTries;
                const bool last = ++g_visit.tries >= most;
                logger::info("{}: the player changed the subject with {} ({} of {}).", Label(), Name(a_npc), g_visit.tries, most);
                SkyrimNet::Sidestepped(a_npc, g_visit.kind, last);
                ReplyThen(last ? Next::kLeave : Next::kAsk, a_when);
                break;
            }
            }
        }

        void Picked(std::uint32_t a_ask, int a_answer)
        {
            auto* npc = RE::TESForm::LookupByID<RE::Actor>(g_visit.npc);
            if (!npc || a_ask != g_visit.ask || g_visit.step != Step::kMenu) {
                return;
            }
            if (a_answer >= 0) {
                // a drink is only taken or refused; otherwise the first line changes the subject
                const int i = g_visit.want == Want::kDrink ? a_answer + 1 : a_answer;
                Handle(npc, i == 0 ? Answer::kNeutral : i == 1 ? Answer::kYes : Answer::kNo, Clock::now(), false, false);
                return;
            }
            switch (a_answer) {
            case -2:  // the menu did not open
                SetStep(Step::kBeforeBox);
                break;
            default:  // typing, or closed the menu
                SetStep(Step::kWaiting);
                break;
            }
        }

        bool Ask(RE::Actor* a_npc, bool a_first)
        {
            const auto seq = ++g_askSeq;
            g_visit.ask    = seq;
            const std::vector<const char*> lines =
                g_visit.kind == Kind::kDrunk && g_visit.want == Want::kDrink ?
                    std::vector<const char*>{ "Pour me one... go on.", "Nah... had enough." } :
                g_visit.kind == Kind::kDrunk ?
                    std::vector<const char*>{ "Hey... lesh talk about somethin' else.", "Mmm... c'mere, you.", "Nah... not interested." } :
                g_visit.kind == Kind::kSpouse ?
                    std::vector<const char*>{ "Tell me about your day first.", "Come to bed with me.", "Not tonight." } :
                    std::vector<const char*>{ "Let's talk about something else.", "I'd like that. Come here.", "No. I'm not interested." };
            if (!AnimusLink::AskPlayer(a_npc, SkyrimNet::VisitorSituation(a_npc, g_visit.kind, g_visit.want, g_visit.drinks, a_first), lines, a_first,
                                       [seq](int a_answer) { Picked(seq, a_answer); })) {
                return false;
            }
            SetStep(Step::kMenu);
            return true;
        }

        void TickVisit()
        {
            if (!g_visit.npc) {
                return;
            }
            const auto id  = g_visit.npc;
            auto*      npc = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!npc || !DrunkApproach::SnapshotVisitor(id, g_visit.kind)) {  // a fight, a blackout, or the player walked off
                g_visit  = {};
                g_awaits = 0;
                if (npc) {
                    AnimusLink::EndTalk(npc);
                }
                return;
            }
            const auto waited = Clock::now() - g_visit.since;
            switch (g_visit.step) {
            case Step::kStart:
                if (g_visit.want == Want::kAssault) {
                    Assault(npc);
                } else if (!AnimusLink::HasDialogueMenu()) {
                    SkyrimNet::VisitorSpeaks(npc, g_visit.kind, g_visit.want, g_visit.drinks);
                    SetStep(Step::kBeforeBox);
                } else if (!Ask(npc, true) && waited > kAskLimit) {
                    Leave(npc, "no chance to ask");
                }
                break;
            case Step::kBeforeBox:
                if (SkyrimNet::FinishedSpeaking(id, g_visit.since) && AnimusLink::CanAskYesNo()) {
                    SetStep(Step::kBox);
                    if (!AnimusLink::AskYesNo(Strings::Format(g_visit.want == Want::kDrink   ? "$OEncounters_DrinkAsk" :
                                                              g_visit.kind == Kind::kSpouse ? "$OEncounters_SpouseAsk" :
                                                                                              "$OEncounters_AdmirerAsk",
                                                              Name(npc)), Strings::Get("$OEncounters_Accept"),
                                              Strings::Get("$OEncounters_Decline"), [id](int a_answer) {
                                                  auto* who = RE::TESForm::LookupByID<RE::Actor>(id);
                                                  if (!who || g_visit.npc != id || g_visit.step != Step::kBox) {
                                                      return;
                                                  }
                                                  if (a_answer == -2) {
                                                      SetStep(Step::kWaiting);
                                                  } else {
                                                      Handle(who, a_answer == 0 ? Answer::kYes : Answer::kNo, Clock::now(), false, true);
                                                  }
                                              })) {
                        SetStep(Step::kWaiting);
                    }
                } else if (waited > kReplyLimit) {
                    SetStep(Step::kWaiting);
                }
                break;
            case Step::kWaiting:
                if (AnimusLink::IsTalking(npc)) {  // the text box is open, or they are answering
                    g_visit.since = Clock::now();
                } else if (waited > kSilenceLimit) {
                    if (g_visit.want != Want::kDrink) {
                        SkyrimNet::Ignored(npc, g_visit.kind);
                    }
                    Leave(npc, "no answer");
                }
                break;
            case Step::kReply:
                if ((AnimusLink::IsTalking(npc) || !SkyrimNet::FinishedSpeaking(id, g_visit.since)) && waited <= kReplyLimit) {
                    break;
                }
                switch (g_visit.next) {
                case Next::kAsk:
                    if (!AnimusLink::HasDialogueMenu()) {
                        SetStep(Step::kWaiting);
                    } else if (!Ask(npc, false) && waited > kReplyLimit + kAskLimit) {
                        Leave(npc, "no chance to ask again");
                    }
                    break;
                case Next::kScene:
                    StartScene(npc);
                    break;
                case Next::kAssault:
                    Assault(npc);
                    break;
                case Next::kAfterDrink:
                    DrunkApproach::LetBlackoutIn();
                    SetStep(Step::kSettle);
                    break;
                case Next::kLeave:
                    Leave(npc, "turned down");
                    break;
                }
                break;
            case Step::kSettle:
                if (waited < kSettle) {
                    break;
                }
                if (!DrunkApproach::KeepBlackoutOut()) {
                    Leave(npc, "blackout");
                } else if (!Chance(kSameAgain)) {
                    DrunkApproach::FollowUp(id);
                    Leave(npc, "someone else may step in");
                } else if (const auto want = DrunkApproach::NextWant(npc, true); want == Want::kNothing) {
                    Leave(npc, "just the drink");
                } else {
                    g_visit.want  = want;
                    g_visit.tries = 0;
                    SetStep(Step::kStart);
                }
                break;
            default:
                break;
            }
        }

        // Percent. The longer a spouse has had the chance without coming, the likelier: back from a trip, they missed the player.
        int SpouseChance(RE::Actor* a_npc, float a_interest, float a_now)
        {
            const auto  it     = g_until.find(a_npc->GetFormID());
            const float missed = it == g_until.end() ? kMissedDays : std::clamp(a_now - it->second, 0.0f, kMissedDays);
            return std::min(static_cast<int>(a_interest * kComeChance * (1.0f + missed)), 90);
        }

        // Now and then, a spouse at home or the most interested admirer nearby may come over.
        void LookForVisitor(RE::PlayerCharacter* a_player, RE::ProcessLists* a_lists, float a_now, bool a_admirers, bool a_spouses)
        {
            if (Clock::now() < g_nextLook) {
                return;
            }
            g_nextLook = Clock::now() + kLookEvery;
            if (a_player->IsSneaking()) {
                return;
            }
            const float gap          = Gap();
            const bool  othersOpen   = a_now - g_lastAdmirer >= gap;
            const bool  followerOpen = a_now - g_lastFollower >= gap;
            RE::Actor*  admirer      = nullptr;
            RE::Actor*  spouse       = nullptr;
            float       most         = kInterested;
            float       fondest      = kSpouseInterest;
            for (auto& handle : a_lists->highActorHandles) {
                auto  ptr = handle.get();
                auto* npc = ptr.get();
                if (!DrunkApproach::EligibleVisitor(npc) || !Ready(npc->GetFormID(), a_now) || !FreeToCome(npc)) {
                    continue;
                }
                const float interest = AnimusLink::Interest(npc, a_player);
                if (IsSpouse(npc)) {
                    if (a_spouses && interest >= fondest && AnimusLink::Pleasure(npc) >= kSpousePleasure &&
                        AnimusLink::Stress(npc) < kSpouseStress) {
                        spouse  = npc;
                        fondest = interest;
                    }
                    continue;
                }
                bool unused = false;
                if (a_admirers && (npc->IsPlayerTeammate() ? followerOpen : othersOpen) && interest >= most &&
                    npc->HasLineOfSight(a_player, unused)) {
                    admirer = npc;
                    most    = interest;
                }
            }
            if (spouse && Chance(SpouseChance(spouse, fondest, a_now)) && DrunkApproach::SNVisit(spouse, Kind::kSpouse)) {
                logger::info("Spouse: {} comes over (interest {:.0f}).", Name(spouse), fondest);
            } else if (admirer && Chance(static_cast<int>(most * kComeChance)) && DrunkApproach::SNVisit(admirer, Kind::kAdmirer)) {
                logger::info("Admirer: {} comes over (interest {:.0f}).", Name(admirer), most);
            }
        }

        bool OfferFlirt(RE::Actor* a_npc)
        {
            const auto* cfg = Config::GetSingleton();
            return cfg->SeductionActive() && cfg->seductionTalkLine && a_npc && CanBeSeduced(a_npc->GetFormID());
        }

        // Ends the wait for the player's answer. a_why is logged when the seduction came to nothing.
        void EndGivingIn(const char* a_why)
        {
            const auto id = std::exchange(g_giving, {}).npc;
            if (auto* npc = RE::TESForm::LookupByID<RE::Actor>(id)) {
                Script::Call("OESkyrimNet", "Approach", npc, false);
            }
            SkyrimNet::ForgetFlirt(id);
            if (a_why) {
                SkyrimNet::ReleaseBusy(id);
                logger::info("Seduction: {:08X} gave in, but it came to nothing ({}).", id, a_why);
            }
        }

        void BoxAnswered(RE::FormID a_id, int a_answer)
        {
            if (g_giving.npc != a_id || !g_giving.asking) {
                return;
            }
            if (a_answer == 0) {
                g_giving.asking   = false;
                g_giving.accepted = true;
                g_giving.since    = Clock::now();
                return;
            }
            EndGivingIn(a_answer == 1 ? "the player declined" : "the box did not open");
            if (a_answer == 1) {
                SkyrimNet::Declined(RE::TESForm::LookupByID<RE::Actor>(a_id));
            }
        }

        void TickGivingIn()
        {
            if (!g_giving.npc || g_giving.asking) {
                return;
            }
            auto*      npc    = RE::TESForm::LookupByID<RE::Actor>(g_giving.npc);
            auto*      player = RE::PlayerCharacter::GetSingleton();
            const auto waited = Clock::now() - g_giving.since;
            if (player && Children::AwakeNear(player)) {
                EndGivingIn("a child is awake nearby");
            } else if (!DrunkApproach::EligibleVisitor(npc) || !player || player->IsInCombat()) {
                EndGivingIn("a fight, or they are too far apart");
            } else if (g_giving.accepted) {
                if (DrunkApproach::CanStartVisit()) {
                    EndGivingIn(nullptr);
                    if (!DrunkApproach::SNSeduced(npc)) {
                        SkyrimNet::ReleaseBusy(npc->GetFormID());
                        logger::info("Seduction: the scene could not start.");
                    }
                } else if (waited > kAcceptLimit) {
                    EndGivingIn("the player was not free");
                }
            } else if (waited > kGiveInLimit) {
                EndGivingIn("no chance to ask the player");
            } else if (waited >= kGiveInMin && (waited > kGiveInSpeech || !SkyrimNet::IsSpeaking(g_giving.npc)) &&
                       DrunkApproach::CanStartVisit() && AnimusLink::CanAskYesNo()) {
                const auto id   = g_giving.npc;
                g_giving.asking = true;
                if (!AnimusLink::AskYesNo(Strings::Format("$OEncounters_SeductionAsk", Name(npc)), Strings::Get("$OEncounters_Accept"),
                                          Strings::Get("$OEncounters_Decline"), [id](int a_answer) { BoxAnswered(id, a_answer); })) {
                    g_giving.asking = false;
                }
            }
        }
    }

    void Install()
    {
        if (SkyrimNet::ActionsActive()) {
            AnimusLink::AddTalkLine("Flirts with them openly, hoping to seduce them.", OfferFlirt,
                                    [](RE::Actor* a_npc) { SkyrimNet::Flirted(a_npc); });
        }
    }

    void Tick()
    {
        TickGivingIn();
        TickVisit();
        const auto*                    cfg    = Config::GetSingleton();
        auto*                          player = RE::PlayerCharacter::GetSingleton();
        auto*                          lists  = RE::ProcessLists::GetSingleton();
        std::unordered_map<RE::FormID, std::string> seducible;
        const bool                     admire  = cfg->AdmirersActive();
        const bool                     propose = cfg->SpouseActive();
        const bool                     seduce  = cfg->SeductionActive();
        const bool                     free    = DrunkApproach::CanStartVisit();
        // Seducible also while the dialogue menu is open: "Let's talk..." asks for the NPC's answer just after it closes.
        if (player && lists && !g_giving.npc && !Children::AwakeNear(player) && (free ? admire || propose || seduce : seduce && DrunkApproach::CanStartVisit(true))) {
            const float now         = Now();
            for (auto& handle : lists->highActorHandles) {
                auto  ptr = handle.get();
                auto* npc = ptr.get();
                if (!DrunkApproach::EligibleVisitor(npc)) {
                    continue;
                }
                if (seduce && Ready(npc->GetFormID(), now, g_seduceUntil)) {
                    seducible[npc->GetFormID()] = SeductionLine(npc, player);
                }
            }
            if (free && (admire || propose)) {
                LookForVisitor(player, lists, now, admire, propose && PrivatePlace(player));
            }
        }
        std::scoped_lock l(g_lock);
        g_seducible = std::move(seducible);
    }

    bool CanBeSeduced(RE::FormID a_npc)
    {
        std::scoped_lock l(g_lock);
        return g_seducible.contains(a_npc);
    }

    std::string SeductionText(RE::FormID a_npc)
    {
        std::string out;
        {
            std::scoped_lock l(g_lock);
            if (const auto it = g_seducible.find(a_npc); it != g_seducible.end()) {
                out = it->second;
            }
        }
        if (!out.empty() && SkyrimNet::FlirtReady(a_npc)) {
            out += " If they have won you over, you may give in to them now; if not, you can turn them down.";
        }
        return out;
    }

    void Seduced(RE::Actor* a_npc)
    {
        if (!a_npc || g_giving.npc || !Config::GetSingleton()->SeductionActive() || !DrunkApproach::CanStartVisit(true) ||
            !DrunkApproach::EligibleVisitor(a_npc) || !Ready(a_npc->GetFormID(), Now(), g_seduceUntil)) {
            logger::info("Seduction: {} wanted to give in, but can't now.", Name(a_npc));
            return;
        }
        logger::info("Seduction: {} is giving in.", Name(a_npc));
        g_giving = { a_npc->GetFormID(), false, false, Clock::now() };
        AnimusLink::EndTalk(a_npc);
        SkyrimNet::HoldBusy(a_npc);
        Script::Call("OESkyrimNet", "Approach", a_npc, true);
        std::scoped_lock l(g_lock);
        g_seducible.clear();
    }

    bool FreeToCome(RE::Actor* a_npc)
    {
        const auto* state = a_npc->AsActorState();
        return !a_npc->GetCurrentScene() && !SkyrimNet::IsBusy(a_npc->GetFormID()) &&
               !(state && (state->GetSitSleepState() >= RE::SIT_SLEEP_STATE::kWantToSleep || state->IsUnconscious()));
    }

    std::string OfferTo(RE::FormID a_npc)
    {
        auto* npc = RE::TESForm::LookupByID<RE::Actor>(a_npc);
        if (!npc || g_visit.npc != a_npc) {
            return {};
        }
        const std::string n = Name(npc);
        const std::string p = Name(RE::PlayerCharacter::GetSingleton());
        std::string       out = g_visit.want == Want::kDrink ? n + " has just offered " + p + " a drink." :
                                                               n + " has just propositioned " + p + ", hoping to sleep with them.";
        if (g_visit.kind == Kind::kDrunk) {
            out += " " + p + " is drunk and may slur.";
        }
        return out;
    }

    void VisitorArrived(RE::Actor* a_npc, Kind a_kind, Want a_want)
    {
        const float now = Now();
        if (a_kind == Kind::kDrunk) {
            // the settings' own timing
        } else if (a_kind == Kind::kSpouse) {
            Hold(a_npc->GetFormID(), now + static_cast<float>(Config::GetSingleton()->spouseDays));
        } else {
            (a_npc->IsPlayerTeammate() ? g_lastFollower : g_lastAdmirer) = now;
            Hold(a_npc->GetFormID(), now + kTurnedDownDays);
        }
        SkyrimNet::VisitorReached(a_npc);
        g_visit      = {};
        g_visit.npc  = a_npc->GetFormID();
        g_visit.kind = a_kind;
        g_visit.want = a_want;
        SetStep(Step::kStart);
    }

    bool AwaitsAnswer(RE::FormID a_npc) { return a_npc && g_awaits.load() == a_npc; }

    void Answered(RE::FormID a_npc, Answer a_answer, std::chrono::steady_clock::time_point a_when)
    {
        auto* npc = RE::TESForm::LookupByID<RE::Actor>(a_npc);
        if (!npc || g_visit.npc != a_npc || (g_visit.step != Step::kMenu && g_visit.step != Step::kWaiting)) {
            return;
        }
        if (g_visit.step == Step::kMenu) {  // answered before the menu opened, so it isn't needed
            g_visit.ask = 0;
            AnimusLink::EndTalk(npc);
        }
        Handle(npc, a_answer, a_when, true, false);
    }

    void TurnedDown(RE::Actor* a_npc)
    {
        if (!a_npc) {
            return;
        }
        Hold(a_npc->GetFormID(), Now() + static_cast<float>(Config::GetSingleton()->seductionDays), g_seduceUntil);
        SkyrimNet::TurnedDown(a_npc, Kind::kSeduction, false);
        SkyrimNet::ForgetFlirt(a_npc->GetFormID());
        std::scoped_lock l(g_lock);
        g_seducible.erase(a_npc->GetFormID());
    }

    void Save(SKSE::SerializationInterface* a_intfc)
    {
        if (!a_intfc->OpenRecord(kRecord, kVersion)) {
            return;
        }
        a_intfc->WriteRecordData(g_lastAdmirer);
        a_intfc->WriteRecordData(g_lastFollower);
        for (const auto* map : { &g_until, &g_seduceUntil }) {
            a_intfc->WriteRecordData(static_cast<std::uint32_t>(map->size()));
            for (const auto& [id, until] : *map) {
                a_intfc->WriteRecordData(id);
                a_intfc->WriteRecordData(until);
            }
        }
    }

    void Load(SKSE::SerializationInterface* a_intfc)
    {
        a_intfc->ReadRecordData(g_lastAdmirer);
        a_intfc->ReadRecordData(g_lastFollower);
        for (auto* map : { &g_until, &g_seduceUntil }) {
            std::uint32_t count = 0;
            a_intfc->ReadRecordData(count);
            for (std::uint32_t i = 0; i < count; ++i) {
                RE::FormID id    = 0;
                float      until = 0.0f;
                a_intfc->ReadRecordData(id);
                a_intfc->ReadRecordData(until);
                if (a_intfc->ResolveFormID(id, id)) {
                    (*map)[id] = until;
                }
            }
        }
    }

    void Revert()
    {
        g_lastAdmirer  = -1000.0f;
        g_lastFollower = -1000.0f;
        g_until.clear();
        g_seduceUntil.clear();
        g_giving = {};
        g_visit  = {};
        g_awaits = 0;
        std::scoped_lock l(g_lock);
        g_seducible.clear();
    }
}
