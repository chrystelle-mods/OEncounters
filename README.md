# OEncounters

SKSE plugin for Skyrim SE/AE that starts adult encounters between the player and NPCs through OStim Standalone. Each type of
encounter is switched on separately, and all of them are off by default.

| Encounter | When it happens |
|---|---|
| Surrender | The player presses a key to surrender to the actor under the crosshair or the nearest enemy. Nearby enemies are kept out of combat during the scene. |
| Drunk | While the player is drunk, nearby NPCs may come over to share a drink or proposition the player. |
| Jails | After the player is sent to jail. |
| Inns | After the player sleeps in a rented bed at an inn. |
| Seduction | The player flirts with an NPC, who may give in or turn the player down. Needs SkyrimNet. |
| Admirers | NPCs who are attracted to the player come over and proposition them. Needs SkyrimNet. |
| Spouse | The player's spouse comes to them at home or at an inn. Needs SkyrimNet. |
| Offscreen | No scene is played. Married and courting NPC couples who are not loaded are reported to Animus and to supported pregnancy mods. |

Some encounters can be non-consensual, depending on the settings. Child actors are never picked as the NPC for an encounter.

## Requirements

- Skyrim SE/AE with SKSE64
- Address Library for SKSE Plugins
- OStim Standalone
- Animus, which tracks drunkenness, blackouts, and NPC mood and attraction. The plugin does not check that it is there and can crash
  without it. Seduction, Admirers and Spouse need a version that provides interface 9 of its plugin API.

Optional:

| Mod | Used for |
|---|---|
| SKSE Menu Framework | The settings pages. |
| SkyrimNet | Seduction, Admirers and Spouse, and NPCs that talk about, react to and remember encounters. Needs SkyrimNet 0.25.0 or later. |
| OCreatures | Surrendering to creatures. |
| Baka Motion Data Pack | Paired animations before a scene and while standing between animations. |
| Stress and Fear | Stress from surrendering. |
| OMania, Fertility Mode (also Reloaded, and Fixes and Tweaks), Beeing Female, SGO4IF | Told about offscreen couples. |

## Configuration

The settings are in SKSE Menu Framework under OEncounters, with a page for each encounter type. The Seduction, Admirers, Spouse
and SkyrimNet pages only appear when SkyrimNet is installed.

They are saved to `Data/SKSE/Plugins/OEncounters/settings.json`. The default surrender key is V. The log is `OEncounters.log` in
the SKSE log folder.

## License

GNU General Public License v3.0, see [LICENSE](LICENSE). The SkyrimNet API headers in `src/SkyrimNet/` are MIT licensed, see
[LICENSE-SkyrimNet-SDK](src/SkyrimNet/LICENSE-SkyrimNet-SDK).
