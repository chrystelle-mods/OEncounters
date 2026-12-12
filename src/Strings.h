#pragma once

// Localized text from Interface/Translations/OEncounters_<language>.txt (UTF-16 LE + BOM,
// "$OEncounters_Key<TAB>text"), falling back to ENGLISH. Templates use indexed {0} placeholders.

#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace OE::Strings
{
    // Load the OEncounters translation file for the active language (falls back to ENGLISH).
    // Call once at kDataLoaded. A missing file is harmless — Get() then falls back to the key text.
    void Load();

    // Localized text for a "$OEncounters_*" key. Returns the translated UTF-8 string, or — if there's no entry
    // (or the key isn't '$'-prefixed) — the key with any leading '$' stripped, so a missing translation is
    // legible on screen rather than blank.
    [[nodiscard]] std::string Get(std::string_view a_key);

    namespace detail
    {
        // Runtime-format helper (defined in the .cpp so <format> stays out of headers that only need Get()).
        // Returns the raw template if formatting throws (bad placeholder / arg mismatch) — never throws out.
        [[nodiscard]] std::string VFormat(std::string_view a_template, std::format_args a_args);
    }

    // Get() a template, then substitute its {0}/{1}/... slots with the args. Use for messages that carry
    // runtime values — e.g. Format("$OEncounters_AgentOf", "Azura"). Templates use INDEXED placeholders so a
    // translation can reorder them.
    template <class... Args>
    [[nodiscard]] std::string Format(std::string_view a_key, Args&&... a_args)
    {
        const std::string tmpl = Get(a_key);
        return detail::VFormat(tmpl, std::make_format_args(a_args...));
    }
}
