#include "SkyrimNetLink.h"

#include "AnimusLink.h"
#include "Children.h"
#include "Config.h"
#include "Courtship.h"
#include "DrunkApproach.h"
#include "Script.h"

#include "SkyrimNet/PublicAPI.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <random>
#include <thread>

namespace OE::SkyrimNet
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using json  = nlohmann::json;

        constexpr const char* kEventType         = "oencounters_event";
        constexpr const char* kBusyReason        = "oencounters";
        constexpr const char* kFlirtPrompt       = "oencounters_judge_flirt";
        constexpr const char* kAnswerPrompt      = "oencounters_judge_answer";
        constexpr RE::FormID  kPlayer            = 0x14;
        constexpr float       kApproachDays      = 1.0f;  // game days before the same NPC approaches again
        constexpr float       kNoOutcomeDays     = 3.0f;  // after an approach that came to nothing
        constexpr auto        kOutcomeGap        = std::chrono::seconds(60);
        constexpr auto        kTalkGap           = std::chrono::seconds(120);  // a conversation is over after this much silence
        constexpr auto        kSpeechGap         = std::chrono::milliseconds(1000);  // between two sentences of one reply
        constexpr auto        kSpeechStart       = std::chrono::seconds(8);   // a line that hasn't started by then isn't coming
        constexpr auto        kSpeechLimit       = std::chrono::seconds(30);
        constexpr std::size_t kMaxSaid           = 40;
        constexpr std::size_t kMaxSceneLines     = 6;  // what they said in this scene, so they don't repeat it
        constexpr auto        kSceneQuiet        = std::chrono::seconds(3);  // since anyone last spoke
        constexpr auto        kSpokeOpenGap      = std::chrono::seconds(30);   // said to nobody in particular, until someone answers
        constexpr float       kWitnessRange      = 800.0f;
        constexpr float       kParticipantWeight = 0.7f;
        constexpr float       kWitnessWeight     = 0.5f;

        bool g_connected = false;
        bool g_actions   = false;

        struct Scene
        {
            bool                     active  = false;
            bool                     started = false;
            bool                     sexual  = true;   // a seduction, an admirer or a spouse opens in an idle: false until there is sex
            bool                     lying   = false;
            std::string              kind;
            std::string              drunk = "drunk";  // or "very drunk"
            std::string              intent;
            std::string              where;
            std::string              now;  // what is happening, for the decorator
            std::vector<RE::FormID>  main;
            std::vector<RE::FormID>  secondary;
            std::vector<RE::FormID>  witnesses;
            std::vector<RE::FormID>  busy;
            std::vector<std::string> notes;
            Clock::time_point        nextLine;
            std::size_t              turn = 0;  // whose line is next
            std::vector<std::string> lines;     // said since it started
        };

        std::mutex                                        g_lock;
        Scene                                             g_scene;
        std::vector<RE::FormID>                           g_held;
        std::unordered_map<RE::FormID, float>             g_approachUntil;
        std::unordered_map<RE::FormID, Clock::time_point> g_outcomeAt;

        struct Said
        {
            Clock::time_point when;
            bool              player = false;
        };

        // The player's conversation with one NPC.
        struct Talk
        {
            std::vector<Said>                said;
            std::string                      lastLine;  // the NPC's
            std::optional<Clock::time_point> flirt;     // when the player first flirted
        };

        struct Voice
        {
            bool              speaking = false;
            Clock::time_point started;
            Clock::time_point ended;
        };

        using OpenLine = std::pair<Clock::time_point, std::string>;

        std::unordered_map<RE::FormID, Talk>  g_talks;        // under g_lock
        std::optional<OpenLine>               g_spokeOpen;    // under g_lock: the player's words to nobody in particular
        std::uint32_t                         g_talkSeq = 0;  // under g_lock: goes up when a save loads
        std::unordered_map<RE::FormID, Voice> g_voices;       // under g_lock

        float GameNow()
        {
            const auto* cal = RE::Calendar::GetSingleton();
            return cal ? cal->GetCurrentGameTime() : 0.0f;
        }

        RE::Actor* ActorOf(RE::FormID a_id) { return a_id ? RE::TESForm::LookupByID<RE::Actor>(a_id) : nullptr; }

        std::string NameOf(RE::Actor* a_actor)
        {
            const char* n = a_actor ? a_actor->GetDisplayFullName() : nullptr;
            return n && n[0] ? n : "someone";
        }

        std::string NameOf(RE::FormID a_id) { return NameOf(ActorOf(a_id)); }

        struct Pronouns
        {
            const char* subj;
            const char* obj;
            const char* pos;
            const char* self;
        };

        Pronouns PronounsOf(RE::Actor* a_actor)
        {
            const auto* base = a_actor ? a_actor->GetActorBase() : nullptr;
            return base && base->GetSex() == RE::SEX::kFemale ? Pronouns{ "she", "her", "her", "herself" } :
                                                                Pronouns{ "he", "him", "his", "himself" };
        }

        std::string Names(const std::vector<RE::FormID>& a_ids)
        {
            std::string out;
            for (std::size_t i = 0; i < a_ids.size(); ++i) {
                if (i > 0) {
                    out += i + 1 == a_ids.size() ? " and " : ", ";
                }
                out += NameOf(a_ids[i]);
            }
            return out.empty() ? "someone" : out;
        }

        bool IsNamed(RE::Actor* a_actor)
        {
            const auto* base = a_actor ? a_actor->GetActorBase() : nullptr;
            return a_actor && !a_actor->IsPlayerRef() && !a_actor->IsChild() && !a_actor->IsDead() &&
                   (a_actor->IsPlayerTeammate() || (base && base->IsUnique()));
        }

        std::string Where()
        {
            auto*       player = RE::PlayerCharacter::GetSingleton();
            auto*       loc    = player ? player->GetCurrentLocation() : nullptr;
            const char* n      = loc ? loc->GetName() : nullptr;
            return n && n[0] ? std::string(" at ") + n : std::string();
        }

        bool Contains(const std::vector<RE::FormID>& a_ids, RE::FormID a_id)
        {
            return std::ranges::find(a_ids, a_id) != a_ids.end();
        }

        std::vector<RE::FormID> Ids(const std::vector<RE::Actor*>& a_actors)
        {
            std::vector<RE::FormID> out;
            for (auto* a : a_actors) {
                if (a) {
                    out.push_back(a->GetFormID());
                }
            }
            return out;
        }

        // Adults close to the player who can see what happens, without the people taking part.
        std::vector<RE::FormID> Witnesses(const std::vector<RE::FormID>& a_exclude)
        {
            std::vector<RE::FormID> out;
            auto*       player = RE::PlayerCharacter::GetSingleton();
            auto*       lists  = RE::ProcessLists::GetSingleton();
            const float range  = kWitnessRange;
            if (!player || !lists) {
                return out;
            }
            for (auto& handle : lists->highActorHandles) {
                auto  ptr = handle.get();
                auto* a   = ptr.get();
                if (!a || !a->Is3DLoaded() || a->IsDead() || a->IsChild() || !a->HasKeywordString("ActorTypeNPC") ||
                    Contains(a_exclude, a->GetFormID()) || a->GetParentCell() != player->GetParentCell() ||
                    a->GetPosition().GetDistance(player->GetPosition()) > range) {
                    continue;
                }
                out.push_back(a->GetFormID());
            }
            return out;
        }

        std::vector<std::uint32_t> Loaded(const std::vector<RE::FormID>& a_ids)
        {
            std::vector<std::uint32_t> out;
            for (auto id : a_ids) {
                auto* a = ActorOf(id);
                if (a && a->Is3DLoaded() && !a->IsDead() && !a->IsPlayerRef()) {
                    out.push_back(id);
                }
            }
            return out;
        }

        void Send(const char* a_type, const std::string& a_kind, const std::string& a_intent, const std::string& a_msg,
                  RE::Actor* a_from, RE::Actor* a_to, const std::vector<RE::FormID>& a_audience)
        {
            if (!g_connected || !PublicRegisterEvent || !a_from || !a_from->Is3DLoaded()) {
                return;
            }
            const auto who = Loaded(a_audience);
            if (who.empty()) {
                return;
            }
            const json payload{ { "oe_type", a_type }, { "kind", a_kind }, { "intent", a_intent }, { "msg", a_msg } };
            PublicRegisterEvent(kEventType, payload.dump().c_str(), a_from->GetFormID(), a_to ? a_to->GetFormID() : 0,
                                who.data(), static_cast<std::uint32_t>(who.size()));
        }

        // The NPC says something to the player now.
        void Speak(RE::Actor* a_npc, const std::string& a_narration)
        {
            if (!g_connected || !PublicRegisterEvent || !a_npc || !a_npc->Is3DLoaded()) {
                return;
            }
            const std::uint32_t who[] = { a_npc->GetFormID() };
            PublicRegisterEvent("direct_narration", a_narration.c_str(), a_npc->GetFormID(), kPlayer, who, 1);
        }

        void Remember(RE::FormID a_owner, const std::string& a_text, float a_importance, const char* a_type,
                      const std::string& a_kind, const std::vector<RE::FormID>& a_related)
        {
            if (!g_connected || !PublicAddMemory || !IsNamed(ActorOf(a_owner))) {
                return;
            }
            if (PublicIsMemorySystemReady && !PublicIsMemorySystemReady()) {
                return;
            }
            json related = json::array();
            for (auto id : a_related) {
                if (id != a_owner) {
                    related.push_back(id);
                }
            }
            const std::string tags = json::array({ "oencounters", a_kind }).dump();
            const std::string rel  = related.dump();
            const std::string type = a_type;
            std::thread([a_owner, a_text, a_importance, type, tags, rel] {
                PublicAddMemory(a_owner, a_text.c_str(), a_importance, type.c_str(), "", "", tags.c_str(), rel.c_str());
            }).detach();
        }

        void SetBusy(const std::vector<RE::FormID>& a_ids, std::vector<RE::FormID>& a_set)
        {
            if (!PublicSetActorBusy || !PublicIsActorBusy) {
                return;
            }
            for (auto id : a_ids) {
                if (id != kPlayer && !PublicIsActorBusy(id) && PublicSetActorBusy(id, kBusyReason)) {
                    a_set.push_back(id);
                }
            }
        }

        void ClearBusy(std::vector<RE::FormID>& a_set)
        {
            if (PublicClearActorBusy) {
                for (auto id : a_set) {
                    PublicClearActorBusy(id);
                }
            }
            a_set.clear();
        }

        // Not a creature, nor someone transformed into one.
        bool IsPerson(RE::Actor* a_actor)
        {
            return a_actor && a_actor->HasKeywordString("ActorTypeNPC") && !a_actor->HasKeywordString("ActorTypeCreature");
        }

        // The setting, give or take a quarter.
        Clock::duration LineGap()
        {
            static std::mt19937                   rng{ std::random_device{}() };
            std::uniform_real_distribution<float> spread(0.75f, 1.25f);
            const float                           seconds = static_cast<float>(std::max(Config::GetSingleton()->sceneLinesGap, 30)) * spread(rng);
            return std::chrono::milliseconds(static_cast<std::int64_t>(seconds * 1000.0f));
        }

        bool LinesWanted(const std::string& a_kind)
        {
            const auto* cfg = Config::GetSingleton();
            return a_kind == "jail"      ? cfg->linesJail :
                   a_kind == "surrender" ? cfg->linesSurrender :
                   a_kind == "tavern"    ? cfg->linesInn :
                   a_kind == "seduction" ? cfg->linesSeduction :
                   a_kind == "admirer"   ? cfg->linesAdmirer :
                   a_kind == "spouse"    ? cfg->linesSpouse :
                   a_kind == "drunk"     ? cfg->linesDrunk :
                                           false;
        }

        // What happens, in one clause: past tense for memories, present for those watching.
        std::string Act(const Scene& a_s, bool a_past)
        {
            const std::string m      = Names(a_s.main);
            const std::string s      = Names(a_s.secondary);
            const bool        plural = a_s.main.size() > 1;
            if (a_s.intent == "aggressive") {
                return a_past ? m + " forced " + s + " into sex" : m + (plural ? " are" : " is") + " forcing " + s + " into sex";
            }
            const std::string pair = m + " and " + s + (a_s.kind == "spouse" ? ", a married couple," : "");
            if (!a_s.sexual) {
                return pair + (a_s.lying ? (a_past ? " lay down together" : " are lying down together") :
                                           (a_past ? " spent some time close together" : " are close together"));
            }
            return a_past ? pair + " had sex" : pair + " are having sex";
        }

        // What kind of encounter it is, for those taking part or watching while it happens.
        std::string Context(const Scene& a_s)
        {
            const std::string       p      = NameOf(RE::PlayerCharacter::GetSingleton());
            std::vector<RE::FormID> others = a_s.main;
            std::erase(others, kPlayer);
            if (a_s.kind == "surrender") {
                return ", after " + p + " surrendered to them in a fight";
            }
            if (a_s.kind == "drunk") {
                return ", and " + p + " is " + a_s.drunk;
            }
            if (a_s.kind == "jail") {
                return " in " + p + "'s jail cell";
            }
            if (a_s.kind == "tavern") {
                return " in " + p + "'s rented room at the inn, in the night";
            }
            if (a_s.kind == "seduction") {
                return ", after " + p + " won " + Names(others) + " over";
            }
            if (a_s.kind == "admirer") {
                return ", after " + Names(others) + " propositioned " + p;
            }
            return {};
        }

        std::string Story(const Scene& a_s)
        {
            auto*             player = RE::PlayerCharacter::GetSingleton();
            const std::string p      = NameOf(player);
            std::vector<RE::FormID> others = a_s.main;
            std::erase(others, kPlayer);
            std::string out;
            if (a_s.kind == "surrender") {
                out = p + " surrendered to " + Names(others) + " in a fight" + a_s.where + ", and " + Act(a_s, true) + ".";
            } else if (a_s.kind == "drunk") {
                out = p + " was " + a_s.drunk + a_s.where + ", and " + Act(a_s, true) + ".";
            } else if (a_s.kind == "jail") {
                out = "In a jail cell" + a_s.where + ", " + Act(a_s, true) + ".";
            } else if (a_s.kind == "seduction") {
                out = p + " won " + Names(others) + " over" + a_s.where + ", and " + Act(a_s, true) + ".";
            } else if (a_s.kind == "admirer") {
                out = Names(others) + " propositioned " + p + a_s.where + ", and " + Act(a_s, true) + ".";
            } else if (a_s.kind == "spouse") {
                out = Names(others) + " wanted " + p + a_s.where + ", and " + Act(a_s, true) + ".";
            } else if (a_s.kind == "tavern") {
                out = Names(others) + " came to " + p + "'s rented room" + a_s.where + " in the night, and " + Act(a_s, true) + ".";
            } else {
                out = Act(a_s, true) + a_s.where + ".";
            }
            for (const auto& n : a_s.notes) {
                out += " " + n;
            }
            return out;
        }

        void RememberScene(const Scene& a_s)
        {
            const std::string       story    = Story(a_s);
            std::vector<RE::FormID> everyone = a_s.main;
            everyone.insert(everyone.end(), a_s.secondary.begin(), a_s.secondary.end());
            for (auto id : everyone) {
                const bool victim = a_s.intent == "aggressive" && Contains(a_s.secondary, id);
                Remember(id, story, kParticipantWeight, victim ? "TRAUMA" : "EXPERIENCE", a_s.kind, everyone);
            }
            for (auto id : a_s.witnesses) {
                Remember(id, NameOf(id) + " saw it happen. " + story, kWitnessWeight, "EXPERIENCE", a_s.kind, everyone);
            }
            logger::info("SkyrimNet: {} taking part and {} watching remember: {}", everyone.size(), a_s.witnesses.size(), story);
        }

        std::string KindOf(const std::string& a_metadata)
        {
            if (a_metadata == "OEncountersSurrender") {
                return "surrender";
            }
            if (a_metadata == "OEncountersDrunk") {
                return "drunk";
            }
            if (a_metadata == "OEncountersJail") {
                return "jail";
            }
            if (a_metadata == "OEncountersTavern") {
                return "tavern";
            }
            return a_metadata;
        }

        // ---- decorator (SkyrimNet's worker threads) ----

        std::string SceneText(RE::Actor* a_actor)
        {
            if (!a_actor) {
                return {};
            }
            const auto       id = a_actor->GetFormID();
            std::scoped_lock l(g_lock);
            if (!g_scene.active || !g_scene.started) {
                return {};
            }
            if (Contains(g_scene.main, id) || Contains(g_scene.secondary, id)) {
                return "Right now, " + g_scene.now + ".";
            }
            if (Contains(g_scene.witnesses, id)) {
                return "Right now, close by and in plain sight, " + g_scene.now + ".";
            }
            return {};
        }

        // ---- actions (eligibility on SkyrimNet's worker threads, execution marshalled to the main thread) ----

        bool OutcomeReady(RE::FormID a_id)
        {
            std::scoped_lock l(g_lock);
            const auto       it = g_outcomeAt.find(a_id);
            return it == g_outcomeAt.end() || Clock::now() - it->second > kOutcomeGap;
        }

        void MarkOutcome(RE::FormID a_id)
        {
            std::scoped_lock l(g_lock);
            g_outcomeAt[a_id] = Clock::now();
        }

        // ---- what the player and an NPC say to each other ----

        // With g_lock held. Null once they have been silent for a while.
        Talk* TalkWith(RE::FormID a_id)
        {
            const auto it = g_talks.find(a_id);
            if (it == g_talks.end() || it->second.said.empty() || Clock::now() - it->second.said.back().when > kTalkGap) {
                return nullptr;
            }
            return &it->second;
        }

        // With g_lock held.
        void Heard(RE::FormID a_id, bool a_player, Clock::time_point a_when)
        {
            if (!TalkWith(a_id)) {
                g_talks[a_id] = Talk{};
            }
            auto& said = g_talks[a_id].said;
            said.push_back({ a_when, a_player });
            if (said.size() > kMaxSaid) {
                said.erase(said.begin());
            }
        }

        // Ask the AI about the player's line to an NPC. a_done gets its JSON answer, or null, on one of SkyrimNet's threads.
        void Judge(const char* a_prompt, RE::FormID a_id, const std::string& a_line, const std::string& a_before,
                   std::function<void(const json&)> a_done)
        {
            Script::OnMain([prompt = std::string(a_prompt), a_id, a_line, a_before, a_done] {
                const json ctx{ { "speaker", NameOf(RE::PlayerCharacter::GetSingleton()) },
                                { "listener", NameOf(a_id) },
                                { "before", a_before },
                                { "line", a_line },
                                { "offer", Courtship::OfferTo(a_id) } };
                const bool sent = PublicSendCustomPromptToLLM(
                    prompt.c_str(), "", ctx.dump(-1, ' ', false, json::error_handler_t::replace).c_str(),
                    [prompt, a_done](const char* a_response, int a_success) {
                        const std::string text  = a_response ? a_response : "";
                        const auto        open  = text.find('{');
                        const auto        close = text.rfind('}');
                        json              j;
                        if (a_success == 1 && open != std::string::npos && close != std::string::npos && close > open) {
                            j = json::parse(text.substr(open, close - open + 1), nullptr, false);
                        }
                        if (!j.is_object()) {
                            logger::warn("SkyrimNet: no usable answer from {}: {}", prompt, text.substr(0, 200));
                            j = nullptr;
                        }
                        a_done(j);
                    });
                if (!sent) {
                    logger::warn("SkyrimNet: {} could not be sent.", prompt);
                    a_done(nullptr);
                }
            });
        }

        std::string LastLine(RE::FormID a_id)
        {
            std::scoped_lock l(g_lock);
            const auto*      talk = TalkWith(a_id);
            return talk ? talk->lastLine : std::string();
        }

        // Is the player's line a flirt? It counts from when it was said.
        void JudgeFlirt(RE::FormID a_id, const std::string& a_line, Clock::time_point a_when)
        {
            const auto* cfg = Config::GetSingleton();
            if (!cfg->SeductionActive() || !cfg->seductionTyped || !Courtship::CanBeSeduced(a_id)) {
                return;
            }
            std::uint32_t seq = 0;
            {
                std::scoped_lock l(g_lock);
                const auto*      talk = TalkWith(a_id);
                if (!talk || talk->flirt) {
                    return;
                }
                seq = g_talkSeq;
            }
            Judge(kFlirtPrompt, a_id, a_line, LastLine(a_id), [a_id, a_when, seq](const json& a_json) {
                const bool known = a_json.is_object() && a_json.contains("flirting") && a_json["flirting"].is_boolean();
                const bool flirt = known && a_json["flirting"].get<bool>();
                logger::info("Seduction: the player's line to {:08X} was {}.", a_id, flirt ? "a flirt" : known ? "not a flirt" : "not judged");
                std::scoped_lock l(g_lock);
                auto*            talk = TalkWith(a_id);
                if (flirt && talk && !talk->flirt && seq == g_talkSeq) {
                    talk->flirt = a_when;
                }
            });
        }

        // What the player typed or said to someone who came over: yes, no, or neither. Anything unclear is neither.
        void JudgeAnswer(RE::FormID a_id, const std::string& a_line, Clock::time_point a_when)
        {
            Judge(kAnswerPrompt, a_id, a_line, LastLine(a_id), [a_id, a_when](const json& a_json) {
                const auto answer = a_json.is_object() && a_json.contains("answer") && a_json["answer"].is_string() ?
                                        a_json["answer"].get<std::string>() :
                                        std::string("unclear");
                logger::info("Visit: the player's line to {:08X} means {}.", a_id, answer);
                const auto meaning = answer == "yes" ? Courtship::Answer::kYes :
                                     answer == "no"  ? Courtship::Answer::kNo :
                                                       Courtship::Answer::kNeutral;
                Script::OnMain([a_id, meaning, a_when] { Courtship::Answered(a_id, meaning, a_when); });
            });
        }

        void JudgeLine(RE::FormID a_id, const std::string& a_line, Clock::time_point a_when)
        {
            if (a_line.empty() || !PublicSendCustomPromptToLLM) {
                return;
            }
            if (Courtship::AwaitsAnswer(a_id)) {
                JudgeAnswer(a_id, a_line, a_when);
            } else {
                JudgeFlirt(a_id, a_line, a_when);
            }
        }

        // Called on SkyrimNet's threads for every line of dialogue.
        void OnLine(const char* a_json)
        {
            const auto j = json::parse(a_json ? a_json : "", nullptr, false);
            if (!j.is_object()) {
                return;
            }
            const auto id = [&j](const char* a_key) {
                const auto it = j.find(a_key);
                return it != j.end() && it->is_number_unsigned() ? it->get<RE::FormID>() : 0u;
            };
            const auto  from = id("originatingActorFormId");
            const auto  to   = id("targetActorFormId");
            const auto  now  = Clock::now();
            std::string type;
            if (const auto it = j.find("type"); it != j.end() && it->is_string()) {
                type = it->get<std::string>();
            }
            std::string line;
            if (const auto data = j.find("data"); data != j.end()) {
                const auto d = data->is_string() ? json::parse(data->get<std::string>(), nullptr, false) : *data;
                if (d.is_object() && d.contains("dialogue") && d["dialogue"].is_string()) {
                    line = d["dialogue"].get<std::string>();
                }
            }
            if (from == kPlayer) {
                const bool aimed = to && to != kPlayer;
                if (type == "dialogue_player") {
                    // Picked in the dialogue menu: only the lines of "Let's talk..." are the player's own words.
                    if (aimed) {
                        Script::OnMain([to, now] {
                            if (AnimusLink::IsTalking(ActorOf(to))) {
                                std::scoped_lock l(g_lock);
                                Heard(to, true, now);
                            }
                        });
                    }
                    return;
                }
                if (type == "dialogue") {
                    return;
                }
                {
                    std::scoped_lock l(g_lock);
                    if (aimed) {
                        g_spokeOpen.reset();
                        Heard(to, true, now);
                    } else {
                        g_spokeOpen.emplace(now, line);
                    }
                }
                if (aimed) {
                    JudgeLine(to, line, now);
                }
                return;
            }
            if (!from || (to && to != kPlayer)) {
                return;
            }
            std::optional<OpenLine> answered;
            {
                std::scoped_lock l(g_lock);
                answered = std::exchange(g_spokeOpen, std::nullopt);
                if (answered && now - answered->first > kSpokeOpenGap) {
                    answered.reset();
                }
                if (answered) {
                    Heard(from, true, answered->first);
                }
            }
            if (answered) {
                JudgeLine(from, answered->second, answered->first);
            }
            std::scoped_lock l(g_lock);
            Heard(from, false, now);
            g_talks[from].lastLine = line;
            if (g_scene.active && g_scene.started && !line.empty() && (Contains(g_scene.main, from) || Contains(g_scene.secondary, from))) {
                g_scene.lines.push_back(line);
                if (g_scene.lines.size() > kMaxSceneLines) {
                    g_scene.lines.erase(g_scene.lines.begin());
                }
            }
        }

        void ForgetSpeech(RE::FormID a_id)
        {
            std::scoped_lock l(g_lock);
            g_talks.erase(a_id);
            g_spokeOpen.reset();
        }

        void RegisterActions()
        {
#ifndef _DEBUG
            if (!PublicRegisterCPPAction) {
                return;
            }
            const auto reg = [](const char* a_name, const char* a_desc, const char* a_schema,
                                std::function<bool(RE::Actor*)> a_eligible,
                                std::function<bool(RE::Actor*, const std::string&)> a_exec) {
                const bool ok = PublicRegisterCPPAction(
                    a_name, a_desc, std::move(a_eligible),
                    [a_exec](RE::Actor* a_npc, std::string a_params) { return a_npc && a_exec(a_npc, a_params); }, "", "CPP",
                    50, a_schema, "", "", "");
                if (!ok) {
                    logger::warn("SkyrimNet: failed to register action {}.", a_name);
                }
                return ok;
            };

            constexpr auto kNoParams = "{}";
            const auto seducible = [](RE::Actor* a) {
                return Courtship::CanBeSeduced(a->GetFormID()) && OutcomeReady(a->GetFormID()) && FlirtReady(a->GetFormID());
            };
            const bool ok = reg("OE_SeductionStartSex",
                "Give in to the player's seduction and go to bed with them, here and now. Use only when the player has been "
                "seducing you, has won you over, and you both clearly want it in this conversation.",
                kNoParams,
                seducible,
                [](RE::Actor* a, const std::string&) {
                    MarkOutcome(a->GetFormID());
                    Script::OnMain([a] { Courtship::Seduced(a); });
                    return true;
                });
            reg("OE_SeductionTurnedDown",
                "Turn down the player's attempt to seduce you. Use when they are trying to get you into bed and you decide "
                "you are not interested.",
                kNoParams,
                seducible,
                [](RE::Actor* a, const std::string&) {
                    MarkOutcome(a->GetFormID());
                    Script::OnMain([a] { Courtship::TurnedDown(a); });
                    return true;
                });
            g_actions = ok;
#endif
        }

        void RegisterDecorators()
        {
#ifndef _DEBUG
            if (PublicRegisterDecorator &&
                !PublicRegisterDecorator("oencounters_scene",
                                         "OEncounters: the encounter this actor is taking part in or watching right now, or empty",
                                         [](RE::Actor* a) { return SceneText(a); })) {
                logger::warn("SkyrimNet: failed to register decorator oencounters_scene.");
            }
            if (PublicRegisterDecorator &&
                !PublicRegisterDecorator("oencounters_seduction",
                                         "OEncounters: how easily this actor can be seduced by the player right now, or empty",
                                         [](RE::Actor* a) { return a ? Courtship::SeductionText(a->GetFormID()) : std::string(); })) {
                logger::warn("SkyrimNet: failed to register decorator oencounters_seduction.");
            }
#endif
        }
    }

    void Connect()
    {
        if (!GetModuleHandleA("SkyrimNet") || !FindFunctions() || !PublicGetVersion) {
            logger::info("SkyrimNet: not installed.");
            return;
        }
        const int ver = PublicGetVersion();
        if (ver < 5) {
            logger::warn("SkyrimNet API v{} is too old (v5+ needed); integration off.", ver);
            return;
        }
        g_connected = true;
        RegisterDecorators();
        RegisterActions();
#ifndef _DEBUG
        for (const char* type : { "dialogue", "dialogue_player", "dialogue_player_text", "dialogue_player_stt" }) {
            if (!PublicRegisterEventCallback || !PublicRegisterEventCallback(type, OnLine)) {
                logger::warn("SkyrimNet: not told about {} lines; some actions may never be offered.", type);
            }
        }
#endif
        logger::info("SkyrimNet API v{} connected (actions {}).", ver, g_actions);
    }

    bool Connected() { return g_connected; }
    bool ActionsActive() { return g_actions; }

    void OnGameLoad()
    {
        if (!g_connected) {
            return;
        }
        {
            std::scoped_lock l(g_lock);
            ClearBusy(g_scene.busy);
            ClearBusy(g_held);
            g_scene  = Scene{};
            g_approachUntil.clear();
            g_outcomeAt.clear();
            g_talks.clear();
            g_voices.clear();
            g_spokeOpen.reset();
            ++g_talkSeq;
        }
        Script::Call("OESkyrimNet", "RegisterSchema");
    }

    void SceneStarting(const std::string& a_kind, const std::string& a_intent, const std::vector<RE::Actor*>& a_main,
                       const std::vector<RE::Actor*>& a_secondary)
    {
        if (!g_connected) {
            return;
        }
        auto main      = Ids(a_main);
        auto secondary = Ids(a_secondary);
        Script::OnMain([kind = KindOf(a_kind), intent = a_intent, main, secondary]() mutable {
            if (kind == "drunk") {
                kind = DrunkApproach::SceneKind();
            }
            std::scoped_lock l(g_lock);
            ClearBusy(g_scene.busy);
            g_scene = Scene{};
            if (kind.empty() || main.empty() || secondary.empty()) {
                return;
            }
            g_scene.active    = true;
            g_scene.drunk     = DrunkApproach::Level() >= 2 ? "very drunk" : "drunk";
            g_scene.sexual    = intent == "aggressive" || (kind != "seduction" && kind != "admirer" && kind != "spouse");
            g_scene.kind      = kind;
            g_scene.intent    = intent;
            g_scene.main      = main;
            g_scene.secondary = secondary;
            g_scene.where     = Where();
            g_scene.now       = Act(g_scene, false) + Context(g_scene);
        });
    }

    namespace
    {
        void SendSceneStart(const Scene& a_scene)
        {
            auto audience = a_scene.witnesses;
            audience.insert(audience.end(), a_scene.main.begin(), a_scene.main.end());
            audience.insert(audience.end(), a_scene.secondary.begin(), a_scene.secondary.end());
            auto*      from = ActorOf(a_scene.main.front());
            auto*      to   = ActorOf(a_scene.secondary.front());
            const bool npc  = from && !from->IsPlayerRef();
            Send("scene_start", a_scene.kind, a_scene.intent, a_scene.now + a_scene.where + ".", npc ? from : to, npc ? to : from, audience);
        }
    }

    void OnSceneAnimation(bool a_sexual, bool a_lying)
    {
        Scene copy;
        {
            std::scoped_lock l(g_lock);
            if (!g_scene.active || g_scene.sexual) {
                return;
            }
            g_scene.sexual = a_sexual;
            g_scene.lying  = g_scene.lying || a_lying;
            g_scene.now    = Act(g_scene, false) + Context(g_scene);
            if (!a_sexual) {
                return;
            }
            auto everyone = g_scene.main;
            everyone.insert(everyone.end(), g_scene.secondary.begin(), g_scene.secondary.end());
            g_scene.witnesses = Witnesses(everyone);
            if (!g_scene.started) {
                return;  // told when it starts
            }
            copy = g_scene;
        }
        SendSceneStart(copy);
    }

    void OnPlayerSceneStart()
    {
        if (!g_connected) {
            return;
        }
        Scene copy;
        {
            std::scoped_lock l(g_lock);
            if (!g_scene.active || g_scene.started) {
                return;
            }
            g_scene.started  = true;
            g_scene.nextLine = Clock::now() + LineGap();
            auto everyone    = g_scene.main;
            everyone.insert(everyone.end(), g_scene.secondary.begin(), g_scene.secondary.end());
            g_scene.witnesses = Witnesses(everyone);
            for (auto id : everyone) {
                if (auto it = std::find(g_held.begin(), g_held.end(), id); it != g_held.end()) {
                    g_held.erase(it);
                    g_scene.busy.push_back(id);
                }
            }
            SetBusy(everyone, g_scene.busy);
            copy = g_scene;
        }
        if (copy.sexual) {
            SendSceneStart(copy);
        }
        if (copy.kind == "tavern") {
            auto*             npc = ActorOf(copy.main.front());
            auto*             player = RE::PlayerCharacter::GetSingleton();
            const std::string n   = NameOf(npc);
            const std::string obj = PronounsOf(player).obj;
            Speak(npc, n + " has slipped into " + NameOf(player) + "'s rented room in the night, woken " + obj +
                           (copy.intent == "aggressive" ? " and taken hold of " + obj + " without asking. " : " and joined " + obj + " in bed. ") + n +
                           " says one short sentence to " + obj + ". It is not a question and needs no answer.");
        }
    }

    // While a scene runs, those taking part say something now and then, in turns. The player is never asked anything.
    void Tick()
    {
        const auto now = Clock::now();
        Scene      copy;
        {
            std::scoped_lock l(g_lock);
            if (!g_connected || !g_scene.active || !g_scene.started || now < g_scene.nextLine) {
                return;
            }
            g_scene.nextLine = now + LineGap();
            if (!Config::GetSingleton()->sceneLines || !LinesWanted(g_scene.kind) || std::ranges::any_of(g_voices, [&](const auto& v) {
                    return (v.second.speaking && now - v.second.started < kSpeechLimit) || now - v.second.ended < kSceneQuiet;
                })) {
                return;
            }
            copy = g_scene;
            ++g_scene.turn;
        }
        auto*                   player = RE::PlayerCharacter::GetSingleton();
        std::vector<RE::Actor*> people;
        for (const auto* side : { &copy.main, &copy.secondary }) {
            for (const auto id : *side) {
                if (auto* a = ActorOf(id); a && !a->IsPlayerRef() && !a->IsDead() && a->Is3DLoaded() && IsPerson(a)) {
                    people.push_back(a);
                }
            }
        }
        if (people.empty() || Children::AwakeNear(player)) {
            return;
        }
        auto*             npc = people[copy.turn % people.size()];
        const std::string n   = NameOf(npc);
        std::string       out = "Right now, " + copy.now + ". " + n + " says one short sentence to " + NameOf(player) +
                          ", in keeping with that and with who " + n + " is. It is not a question and needs no answer.";
        if (!copy.lines.empty()) {
            out += " It is nothing that was already said:";
            for (const auto& line : copy.lines) {
                out += " \"" + line + "\"";
            }
        }
        logger::info("SkyrimNet: {} speaks during the {} scene.", n, copy.kind);
        Speak(npc, out);
    }

    void HoldBusy(RE::Actor* a_npc)
    {
        if (!g_connected || !a_npc || !PublicSetActorBusy || !PublicIsActorBusy) {
            return;
        }
        const auto id = a_npc->GetFormID();
        std::scoped_lock l(g_lock);
        if (std::find(g_held.begin(), g_held.end(), id) != g_held.end() ||
            std::find(g_scene.busy.begin(), g_scene.busy.end(), id) != g_scene.busy.end()) {
            return;
        }
        SetBusy({ id }, g_held);
    }

    void ReleaseBusy(RE::FormID a_npc)
    {
        if (!g_connected || !a_npc) {
            return;
        }
        std::scoped_lock l(g_lock);
        if (auto it = std::find(g_held.begin(), g_held.end(), a_npc); it != g_held.end()) {
            g_held.erase(it);
            if (PublicClearActorBusy) {
                PublicClearActorBusy(a_npc);
            }
        }
    }

    void Flirted(RE::Actor* a_npc)
    {
        if (!a_npc) {
            return;
        }
        const auto       now = Clock::now();
        std::scoped_lock l(g_lock);
        Heard(a_npc->GetFormID(), true, now);
        if (auto& flirt = g_talks[a_npc->GetFormID()].flirt; !flirt) {
            flirt = now;
            logger::info("Seduction: the player picked the flirty line with {}.", NameOf(a_npc));
        }
    }

    bool FlirtReady(RE::FormID a_npc)
    {
        std::scoped_lock l(g_lock);
        const auto*      talk = TalkWith(a_npc);
        if (!talk || !talk->flirt) {
            return false;
        }
        const auto reply = std::ranges::find_if(talk->said, [&](const Said& s) { return !s.player && s.when > *talk->flirt; });
        if (reply == talk->said.end()) {
            return false;
        }
        return (g_spokeOpen && g_spokeOpen->first > reply->when) ||
               std::any_of(reply, talk->said.end(), [&](const Said& s) { return s.player && s.when > reply->when; });
    }

    void ForgetFlirt(RE::FormID a_npc)
    {
        std::scoped_lock l(g_lock);
        if (const auto it = g_talks.find(a_npc); it != g_talks.end()) {
            it->second.flirt.reset();
        }
    }

    void Declined(RE::Actor* a_npc)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const std::string n = NameOf(a_npc);
        const std::string p = NameOf(player);
        Send("refused", "seduction", "lustful", p + " led " + n + " on, then backed out just as " + n + " gave in.", player, a_npc,
             { a_npc->GetFormID() });
        Remember(a_npc->GetFormID(), p + " seduced " + n + Where() + ", then backed out just as " + n + " gave in.", 0.4f, "EXPERIENCE",
                 "seduction", { kPlayer });
    }

    void OnSpeech(RE::FormID a_npc, bool a_started)
    {
        std::scoped_lock l(g_lock);
        auto&            voice = g_voices[a_npc];
        voice.speaking         = a_started;
        (a_started ? voice.started : voice.ended) = Clock::now();
    }

    bool FinishedSpeaking(RE::FormID a_npc, Clock::time_point a_since)
    {
        const auto now    = Clock::now();
        const auto waited = now - a_since;
        if (waited > kSpeechLimit) {
            return true;
        }
        std::scoped_lock l(g_lock);
        const auto       it = g_voices.find(a_npc);
        if (it != g_voices.end() && (it->second.speaking || now - it->second.ended < kSpeechGap)) {
            return false;
        }
        return (it != g_voices.end() && it->second.started > a_since) || waited > kSpeechStart;
    }

    bool IsBusy(RE::FormID a_npc) { return g_connected && PublicIsActorBusy && PublicIsActorBusy(a_npc); }

    bool IsSpeaking(RE::FormID a_npc)
    {
        std::scoped_lock l(g_lock);
        const auto       it = g_voices.find(a_npc);
        return it != g_voices.end() && (it->second.speaking || Clock::now() - it->second.ended < kSpeechGap);
    }

    void OnPlayerSceneEnd()
    {
        if (!g_connected) {
            return;
        }
        Scene copy;
        {
            std::scoped_lock l(g_lock);
            if (!g_scene.active) {
                return;
            }
            ClearBusy(g_scene.busy);
            copy    = g_scene;
            g_scene = Scene{};
        }
        if (!copy.started) {
            return;
        }
        if (auto* player = RE::PlayerCharacter::GetSingleton(); player && player->IsInCombat()) {
            copy.notes.push_back("It was cut short by a fight.");
        }
        RememberScene(copy);
    }

    void Note(const std::string& a_text)
    {
        if (!g_connected) {
            return;
        }
        std::scoped_lock l(g_lock);
        if (g_scene.active) {
            g_scene.notes.push_back(a_text);
        }
    }

    void Surrendered(RE::Actor* a_to)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_to || !player) {
            return;
        }
        auto audience = Witnesses({});
        if (!Contains(audience, a_to->GetFormID())) {
            audience.push_back(a_to->GetFormID());
        }
        Send("surrender", "surrender", "aggressive",
             NameOf(player) + " throws down " + PronounsOf(player).pos + " arms and surrenders to " + NameOf(a_to) + ".", a_to, player,
             audience);
        if (IsPerson(a_to)) {
            const std::string n = NameOf(a_to);
            Speak(a_to, NameOf(player) + " has lost the fight, kneels and surrenders to " + n + ", who means to take advantage of it. " + n +
                            " says one short sentence to " + PronounsOf(player).obj + ". It is not a question and needs no answer.");
        }
    }

    void JailVisitorsArrive(const std::vector<RE::Actor*>& a_guards, bool a_aggressive)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || a_guards.empty() || !player) {
            return;
        }
        const auto        pr   = PronounsOf(player);
        const std::string n    = Names(Ids(a_guards));
        const std::string p    = NameOf(player);
        const bool        many = a_guards.size() > 1;
        Speak(a_guards.front(), n + (many ? " have" : " has") + " come into " + p + "'s jail cell" +
                                    (a_aggressive ? ", meaning to take " + std::string(pr.obj) + " whether " + pr.subj + " wants it or not." :
                                                    ", wanting " + std::string(pr.obj) + "."));
    }

    void OffscreenCouple(RE::Actor* a_first, RE::Actor* a_second, bool a_married)
    {
        if (!g_connected || !a_first || !a_second) {
            return;
        }
        const char* who = a_married ? "spouse" : "sweetheart";
        Remember(a_first->GetFormID(), NameOf(a_first) + " spent an intimate night with " + PronounsOf(a_first).pos + " " + who + ", " +
                                           NameOf(a_second) + ".",
                 0.3f, "EXPERIENCE", "offscreen", { a_second->GetFormID() });
        Remember(a_second->GetFormID(), NameOf(a_second) + " spent an intimate night with " + PronounsOf(a_second).pos + " " + who +
                                            ", " + NameOf(a_first) + ".",
                 0.3f, "EXPERIENCE", "offscreen", { a_first->GetFormID() });
    }

    bool ApproachReady(RE::FormID a_npc)
    {
        std::scoped_lock l(g_lock);
        const auto       it = g_approachUntil.find(a_npc);
        return it == g_approachUntil.end() || GameNow() >= it->second;
    }

    void Approached(RE::Actor* a_npc, DrunkApproach::Want a_want)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const auto        pr  = PronounsOf(player);
        const std::string n   = NameOf(a_npc);
        const std::string p   = NameOf(player);
        std::string       msg = a_want == DrunkApproach::Want::kDrink ? n + " heads over to " + p + ", who is drunk, to share a drink with " + pr.obj + "." :
                                a_want == DrunkApproach::Want::kSex ? n + " heads over to " + p + ", who is drunk, with a gleam in " +
                                                    PronounsOf(a_npc).pos + " eye." :
                                                n + " heads over to " + p + ", who is very drunk.";
        auto audience = Witnesses({ a_npc->GetFormID() });
        audience.push_back(a_npc->GetFormID());
        Send("approach", "drunk", a_want == DrunkApproach::Want::kAssault ? "aggressive" : "lustful", msg, a_npc, player, audience);
    }

    void DrinkShared(RE::Actor* a_npc, bool a_drugged)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const std::string n = NameOf(a_npc);
        const std::string p = NameOf(player);
        auto audience = Witnesses({ a_npc->GetFormID() });
        audience.push_back(a_npc->GetFormID());
        Send("drink", "drunk", "lustful", n + " and " + p + " share a drink.", a_npc, player, audience);
        std::string text = n + " shared a drink with " + p + ", who was " + (DrunkApproach::Level() >= 2 ? "very drunk" : "drunk") + Where() + ".";
        if (a_drugged) {
            text += " " + n + " slipped something into " + PronounsOf(player).pos + " drink.";
        }
        Remember(a_npc->GetFormID(), text, 0.4f, "EXPERIENCE", "drunk", { kPlayer });
    }

    void BrokeFree(RE::Actor* a_npc, DrunkApproach::Kind a_kind)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const bool        drunk = a_kind == DrunkApproach::Kind::kDrunk;
        const std::string kind  = drunk ? "drunk" : "admirer";
        const std::string n     = NameOf(a_npc);
        const std::string p     = NameOf(player);
        auto audience = Witnesses({ a_npc->GetFormID() });
        audience.push_back(a_npc->GetFormID());
        Send("break_free", kind, "aggressive", p + " fights " + n + " off.", a_npc, player, audience);
        Remember(a_npc->GetFormID(),
                 n + " tried to force " + PronounsOf(a_npc).self + " on " + p + (drunk ? ", who was very drunk" : "") + Where() +
                     ", but " + p + " fought " + PronounsOf(a_npc).obj + " off.",
                 0.6f, "EXPERIENCE", kind, { kPlayer });
    }

    void VisitorComing(RE::Actor* a_npc, DrunkApproach::Kind a_kind)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const bool        spouse = a_kind == DrunkApproach::Kind::kSpouse;
        const std::string n      = NameOf(a_npc);
        const std::string p      = NameOf(player);
        const std::string msg    = spouse ? n + " goes over to " + p + ", with romance on " + PronounsOf(a_npc).pos + " mind." :
                                            n + " heads over to " + p + ", drawn to " + PronounsOf(player).obj + ".";
        auto audience = Witnesses({ a_npc->GetFormID() });
        audience.push_back(a_npc->GetFormID());
        Send("approach", spouse ? "spouse" : "admirer", "lustful", msg, a_npc, player, audience);
    }

    namespace
    {
        const char* KindName(DrunkApproach::Kind a_kind)
        {
            return a_kind == DrunkApproach::Kind::kSpouse ? "spouse" : a_kind == DrunkApproach::Kind::kDrunk ? "drunk" : "admirer";
        }
    }

    void VisitorReached(RE::Actor* a_npc) { ForgetSpeech(a_npc->GetFormID()); }

    std::string VisitorSituation(RE::Actor* a_npc, DrunkApproach::Kind a_kind, DrunkApproach::Want a_want, int a_drinks, bool a_first)
    {
        auto*             player = RE::PlayerCharacter::GetSingleton();
        const std::string n      = NameOf(a_npc);
        const std::string p      = NameOf(player);
        const std::string obj    = PronounsOf(player).obj;
        if (a_kind == DrunkApproach::Kind::kDrunk) {
            const std::string before = a_drinks > 0 ? n + " has just had a drink with " + p : n + " has come over to " + p;
            std::string       out    = a_want == DrunkApproach::Want::kDrink ?
                                           before + (a_drinks > 0 ? " and offers " + obj + " another." : " to offer " + obj + " a drink.") :
                                       a_first ? before + (a_drinks > 0 ? " and now tries to get " : ", hoping to get ") + obj + " into bed." :
                                                 n + " wants " + p + " in bed, and " + p + " rambled about something else. " + n + " asks again.";
            return out + " " + p + " is " +
                   (DrunkApproach::Level() >= 2 ? "very drunk: " + p + " slurs badly and barely makes sense." : "drunk, and slurs.");
        }
        if (a_kind == DrunkApproach::Kind::kSpouse) {
            return a_first ? n + " has come to " + p + ", " + PronounsOf(a_npc).pos + " spouse, wanting to make love to " + obj + "." :
                             n + " wants to make love to " + p + ", " + PronounsOf(a_npc).pos + " spouse, who changed the subject. " + n +
                                 " is still hoping.";
        }
        return a_first ? n + " has come over to " + p + ", drawn to " + obj + ", to proposition " + obj + "." :
                         n + " has propositioned " + p + ", who changed the subject. " + n + " is still hoping for a yes.";
    }

    void VisitorSpeaks(RE::Actor* a_npc, DrunkApproach::Kind a_kind, DrunkApproach::Want a_want, int a_drinks)
    {
        Speak(a_npc, VisitorSituation(a_npc, a_kind, a_want, a_drinks, true));
    }

    void VisitorRefused(RE::Actor* a_npc)
    {
        const std::string n = NameOf(a_npc);
        Speak(a_npc, NameOf(RE::PlayerCharacter::GetSingleton()) + " turns " + n + " down. " + n + " answers, and will leave it at that.");
    }

    void Forces(RE::Actor* a_npc, bool a_afterNo)
    {
        auto*             player = RE::PlayerCharacter::GetSingleton();
        const std::string n      = NameOf(a_npc);
        const std::string p      = NameOf(player);
        const std::string obj    = PronounsOf(player).obj;
        Speak(a_npc, (a_afterNo ? p + " has just turned " + n + " down, but " + n + " won't take no for an answer and grabs " + obj + ". " :
                                  n + " has come up to " + p + ", who is very drunk, and grabs " + obj + ". ") +
                         n + " says one short sentence to " + obj + " while doing it.");
    }

    void Sidestepped(RE::Actor* a_npc, DrunkApproach::Kind a_kind, bool a_last)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const std::string n = NameOf(a_npc);
        const std::string p = NameOf(player);
        const bool  spouse = a_kind == DrunkApproach::Kind::kSpouse;
        const char* kind   = KindName(a_kind);
        const bool  keeps  = a_kind == DrunkApproach::Kind::kDrunk && DrunkApproach::Level() >= 2;
        Send("approach", kind, "lustful",
             p + " changes the subject instead of answering " + n + (spouse ? ", who wants to make love. " : "'s proposition. ") +
                 (a_last ? n + " takes the hint and lets it go." :
                  keeps  ? p + " is too drunk to steer anything, and " + n + " simply asks again." :
                           n + " goes along with it, but hasn't given up and hints at it once more."),
             a_npc, player, { a_npc->GetFormID() });
        if (a_last) {
            Remember(a_npc->GetFormID(), n + (spouse ? " wanted to make love to " : " propositioned ") + p + Where() + ", but " + p +
                                             " kept changing the subject, so " + n + " let it go.",
                     0.4f, "EXPERIENCE", kind, { kPlayer });
        }
    }

    void Ignored(RE::Actor* a_npc, DrunkApproach::Kind a_kind)
    {
        const bool        spouse = a_kind == DrunkApproach::Kind::kSpouse;
        const std::string n = NameOf(a_npc);
        const std::string p = NameOf(RE::PlayerCharacter::GetSingleton());
        Remember(a_npc->GetFormID(),
                 n + (spouse ? " wanted to make love to " : " propositioned ") + p + Where() + ", and " + p + " never gave an answer.", 0.4f,
                 "EXPERIENCE", KindName(a_kind), { kPlayer });
    }

    void TurnedDown(RE::Actor* a_npc, DrunkApproach::Kind a_kind, bool a_force)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!g_connected || !a_npc || !player) {
            return;
        }
        const bool        spouse = a_kind == DrunkApproach::Kind::kSpouse;
        const std::string n      = NameOf(a_npc);
        const std::string p      = NameOf(player);
        if (a_kind == DrunkApproach::Kind::kSeduction) {
            Remember(a_npc->GetFormID(), p + " tried to seduce " + n + Where() + ", and " + n + " turned " + PronounsOf(player).obj + " down.",
                     0.4f, "EXPERIENCE", "seduction", { kPlayer });
            return;
        }
        const std::string kind   = KindName(a_kind);
        if (a_force) {
            auto audience = Witnesses({ a_npc->GetFormID() });
            audience.push_back(a_npc->GetFormID());
            Send("refused", kind, "aggressive", p + " turns " + n + " down, but " + n + " will not take no for an answer.", a_npc,
                 player, audience);
            return;
        }
        Remember(a_npc->GetFormID(),
                 spouse ? n + " wanted to make love to " + p + Where() + ", and " + p + " said no." :
                          n + " propositioned " + p + Where() + ", and " + p + " turned " + PronounsOf(a_npc).obj + " down.",
                 spouse ? 0.5f : 0.4f, "EXPERIENCE", kind, { kPlayer });
    }

    void ApproachEnded(RE::Actor* a_npc, bool a_outcome)
    {
        if (!g_connected || !a_npc) {
            return;
        }
        std::scoped_lock l(g_lock);
        g_approachUntil[a_npc->GetFormID()] = GameNow() + (a_outcome ? kApproachDays : kNoOutcomeDays);
    }
}
