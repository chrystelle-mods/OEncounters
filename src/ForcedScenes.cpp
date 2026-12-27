#include "ForcedScenes.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <mutex>
#include <random>
#include <thread>

namespace
{
    struct Scene
    {
        std::string              id;
        std::string              furniture;
        std::vector<std::string> sexes;
    };

    std::mutex         g_lock;
    std::vector<Scene> g_scenes;

    std::string Lower(std::string a_text)
    {
        for (auto& c : a_text) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return a_text;
    }

    bool IsForced(const nlohmann::json& a_json)
    {
        const auto tags = a_json.find("tags");
        return tags != a_json.end() && tags->is_array() && std::ranges::any_of(*tags, [](const auto& a_tag) {
            const auto tag = a_tag.is_string() ? Lower(a_tag.template get<std::string>()) : std::string{};
            return tag == "rape" || tag == "forced";
        });
    }

    void Scan()
    {
        std::vector<Scene> found;
        std::error_code    ec;
        for (std::filesystem::recursive_directory_iterator it{ "Data\\SKSE\\Plugins\\OStim\\scenes", ec }, end; !ec && it != end; it.increment(ec)) {
            try {
                if (!it->is_regular_file() || Lower(it->path().extension().string()) != ".json") {
                    continue;
                }
                Scene scene;
                scene.id = Lower(it->path().stem().string());
                if (OE::ForcedScenes::FirstStageOf(scene.id) != scene.id) {
                    continue;
                }
                std::ifstream     file{ it->path(), std::ios::binary };
                const std::string text{ std::istreambuf_iterator<char>{ file }, {} };
                const auto        lower = Lower(text);
                if (!lower.contains("\"rape\"") && !lower.contains("\"forced\"")) {
                    continue;
                }
                const auto json = nlohmann::json::parse(text, nullptr, true, true);
                if (json.contains("destination") || !IsForced(json)) {
                    continue;
                }
                scene.furniture = Lower(json.value("furniture", ""));
                bool people     = true;
                for (const auto& actor : json.value("actors", nlohmann::json::array())) {
                    people &= !actor.contains("type");
                    scene.sexes.push_back(Lower(actor.value("intendedSex", "")));
                }
                if (people) {
                    found.push_back(std::move(scene));
                }
            } catch (const std::exception& e) {
                logger::warn("Forced scenes: skipped a file: {}", e.what());
            }
        }
        logger::info("Forced scenes: {} animations found.", found.size());
        std::scoped_lock guard{ g_lock };
        g_scenes = std::move(found);
    }
}

namespace OE::ForcedScenes
{
    void BuildAsync() { std::thread(Scan).detach(); }

    std::string FirstStageOf(const std::string& a_id)
    {
        const auto dash = a_id.rfind('-');
        if (dash == std::string::npos || dash + 1 == a_id.size() || a_id.find_first_not_of("0123456789", dash + 1) != std::string::npos) {
            return a_id;
        }
        return a_id.substr(0, dash) + "-1";
    }

    std::vector<std::string> For(const std::vector<RE::Actor*>& a_sorted, std::string_view a_furniture)
    {
        const auto               furniture = Lower(std::string{ a_furniture });
        std::vector<std::string> ids;
        std::scoped_lock         guard{ g_lock };
        for (const auto& scene : g_scenes) {
            const bool place = scene.furniture == furniture || (scene.furniture == "bed" && furniture.contains("bed"));
            if (!place || scene.sexes.size() != a_sorted.size()) {
                continue;
            }
            bool fits = true;
            for (std::size_t i = 0; i < a_sorted.size() && fits; ++i) {
                const auto* base = a_sorted[i] ? a_sorted[i]->GetActorBase() : nullptr;
                fits = base && (scene.sexes[i].empty() || (scene.sexes[i] == "female") == base->IsFemale());
            }
            if (fits) {
                ids.push_back(scene.id);
            }
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::ranges::shuffle(ids, rng);
        return ids;
    }
}
