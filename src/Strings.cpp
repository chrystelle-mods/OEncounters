#include "Strings.h"

#include <unordered_map>

namespace OE::Strings
{
    namespace
    {
        std::unordered_map<std::string, std::string> g_strings;

        std::string ActiveLanguage()
        {
            const auto ini = RE::INISettingCollection::GetSingleton();
            const auto setting = ini ? ini->GetSetting("sLanguage:General") : nullptr;
            if (setting && setting->GetType() == RE::Setting::Type::kString && setting->data.s && *setting->data.s) {
                return setting->data.s;
            }
            return "ENGLISH";
        }

        bool ReadFile(const std::string& a_path, std::wstring& a_out)
        {
            RE::BSResourceNiBinaryStream stream{ a_path };
            if (!stream.good()) {
                return false;
            }

            std::uint16_t bom = 0;
            std::uint64_t read = 0;
            stream.stream->DoRead(&bom, sizeof(bom), read);
            if (read != sizeof(bom) || bom != 0xFEFF) {
                logger::error("Strings: {} must be UTF-16 LE with a BOM.", a_path);
                return false;
            }

            wchar_t buf[4096];
            while (true) {
                stream.stream->DoRead(buf, sizeof(buf), read);
                if (read == 0) {
                    break;
                }
                a_out.append(buf, static_cast<std::size_t>(read / sizeof(wchar_t)));
            }
            return true;
        }

        void Parse(std::wstring_view a_text)
        {
            while (!a_text.empty()) {
                const auto eol = a_text.find(L'\n');
                std::wstring_view line = a_text.substr(0, eol);
                a_text = eol == std::wstring_view::npos ? std::wstring_view{} : a_text.substr(eol + 1);

                if (!line.empty() && line.back() == L'\r') {
                    line.remove_suffix(1);
                }
                if (line.size() < 4 || line.front() != L'$') {
                    continue;
                }
                const auto tab = line.rfind(L'\t');
                if (tab == std::wstring_view::npos || tab < 2) {
                    continue;
                }

                auto key = SKSE::stl::utf16_to_utf8(line.substr(0, tab));
                auto value = SKSE::stl::utf16_to_utf8(line.substr(tab + 1));
                if (key && value) {
                    g_strings.insert_or_assign(std::move(*key), std::move(*value));
                }
            }
        }
    }

    void Load()
    {
        g_strings.clear();

        const auto language = ActiveLanguage();
        std::string path = std::format("Interface\\Translations\\OEncounters_{}.txt", language);
        std::wstring text;
        if (!ReadFile(path, text) && _stricmp(language.c_str(), "ENGLISH") != 0) {
            path = "Interface\\Translations\\OEncounters_ENGLISH.txt";
            ReadFile(path, text);
        }

        Parse(text);
        logger::info("Strings: loaded {} entries from {}.", g_strings.size(), path);
    }

    std::string Get(std::string_view a_key)
    {
        std::string key{ a_key };
        if (const auto it = g_strings.find(key); it != g_strings.end() && !it->second.empty()) {
            return it->second;
        }
        std::string out;
        if (SKSE::Translation::Translate(key, out) && !out.empty()) {
            return out;
        }
        if (!key.empty() && key.front() == '$') {
            return key.substr(1);
        }
        return key;
    }

    namespace detail
    {
        std::string VFormat(std::string_view a_template, std::format_args a_args)
        {
            try {
                return std::vformat(a_template, a_args);
            } catch (const std::format_error&) {
                return std::string{ a_template };
            }
        }
    }
}
