# OEncounters: SkyrimNet integration

With SkyrimNet installed, NPCs know what is happening in an encounter, react to it and remember it. They can also decide for themselves to approach the player. Without SkyrimNet, encounters still run on chance and settings.

This folder holds the content files. The rest is native code in `OEncounters.dll`, which connects only when SkyrimNet is loaded, plus the script `OESkyrimNet`. Sections follow SkyrimNet's content roots (`docs/modding/CONTENT_ROOTS.md` in FatelessAI/SkyrimNet-GamePlugin). Roots not listed are not used.

## `manifest.json`

Layer id `chrystelle.oencounters`. Requires `OEncounters.esp` and SkyrimNet 0.25.0 or later. Marked NSFW.

## `prompts/`

| File | Does | Decorator |
|---|---|---|
| `oencounters_judge_answer.prompt` | What a line the player typed or said answers to someone who came over (admirer, spouse, drunk approacher): yes, no or neither. Sent by the DLL. | none |
| `oencounters_judge_flirt.prompt` | Whether a line the player typed or said is flirting. Sent by the DLL, if that setting is on. | none |
| `submodules/character_bio/0325_oencounters_seduction.prompt` | How easily the player can seduce this character right now. | `oencounters_seduction` |
| `submodules/system_head/0210_oencounters_scene.prompt` | The encounter this character is taking part in or watching. | `oencounters_scene` |

## `triggers/`

All three match the DLL's `oencounters_event` type and make someone nearby react out loud, at most once a minute each.

| File | Someone close by sees |
|---|---|
| `oe_witness_sex.yaml` | consensual sex in the open |
| `oe_witness_forced.yaml` | someone being forced |
| `oe_witness_break_free.yaml` | the drunk player fighting off an attacker |

## `actions/`

No files. `src/SkyrimNetLink.cpp` registers these (release builds only):

| Action | Who | Does |
|---|---|---|
| `OE_SeductionStartSex` | An NPC the player has flirted with, after answering once | Gives in; the player accepts or declines |
| `OE_SeductionTurnedDown` | The same | Turns the player down for some days |

`src/DrunkApproach.cpp` runs the approaches and scenes. `src/Courtship.cpp` decides who can be seduced, admire or proposition, and keeps the cooldowns.

## Outside the content roots

### Decorators

`oencounters_scene` and `oencounters_seduction`, both registered in `src/SkyrimNetLink.cpp`.

### Events

- **`oencounters_event`:** scene starts, surrenders, approaches, shared drinks and breaking free. It goes to those involved and to adults close enough to see. `OESkyrimNet` registers its schema on every load.
- **The visitor speaks first:** an NPC who walks over, a tavern visitor and the lead jail guard are prompted to speak before anything starts.

### Memories

Named participants and witnesses remember a scene. NPCs also remember shared drinks, failed assaults, approaches that were turned down, and nights with a spouse or sweetheart that happen off screen.

### Busy flag

NPCs in a scene are marked busy until it ends.
