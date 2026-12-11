// mod_loader.h — Mod loader (REWRITE-DESIGN.md §4).
//
// A mod is a folder mods/<name>/ with:
//   mod.json      { "name": "...", "version": "...", "description": "..." }
//                 (name is required; without it the mod is disabled)
//   leaders.json  [ { "slot": N, "name": "...", "names_by_lang": {...},
//                     "portrait": {"file": "..."}, ... } ]
//                 Only the fields present are overridden, per slot.
//   strings.json  { "<lang>": { "<entry>": "<text>", ... }, ... }
//                 Per (language, entry) override.
//   rules.json    { ... } — deep-merged into the pack's rules.
//   map.json      { "territories": [ { "id": N, "name_en": "...",
//                     "neighbors": [...], ... } ],
//                   "continents": [ { "id": N, "bonus": M } ] }
//                 Per-territory field overrides; continent bonus goes
//                 through rules.json's reinforcement table instead —
//                 map.json "continents" entries only override the
//                 continent bonus when present.
//   cheats.json   { "cheats": [ { "id": N, "keys": [m1, m2, m3],
//                     "effect": "...", "effect_status": "...", ... } ] }
//                 Same shape as the base data/cheats.json. An entry with
//                 an id already in the pack overrides only the fields
//                 present (keys must be exactly 3 mask bits); an entry
//                 whose id == pack size appends a NEW cheat code — the
//                 keypad is rebuilt from the merged list, so a new code
//                 reusing existing masks needs no new button, while a
//                 code with a new mask adds one. A new code (id 3+) has
//                 no engine effect yet (Fase 2b): firing it is logged.
//                 Entries with a missing/bad id, wrong key count, or an
//                 id past pack size + 1 are skipped with a log line.
//
// Load order: mods are applied in directory-name order; a later mod wins
// a conflict and the conflict is logged. Every override is logged with a
// "MOD: " line (mod name, what changed, old -> new). A broken mod is
// disabled with a clear reason and loading continues with the rest.
// Mods never touch the base data pack on disk — overrides live in memory.
#pragma once
#include <string>
#include <vector>

#include "game_data.h"

namespace aow {

struct ModManifest {
    std::string name;
    std::string version;
    std::string description;
};

struct Mod {
    std::string dirName;   // folder name under mods/
    std::string path;      // full path to the mod folder
    ModManifest manifest;
    JsonValue leaders;   // parsed leaders.json (Null if absent)
    JsonValue strings;   // parsed strings.json (Null if absent)
    JsonValue rules;     // parsed rules.json (Null if absent)
    JsonValue map;       // parsed map.json (Null if absent)
    JsonValue cheats;    // parsed cheats.json (Null if absent)
    bool enabled = false;
    std::string disabledReason;
};

class ModLoader {
   public:
    // Scans modsDir for subfolders containing mod.json. Invalid mods are
    // recorded in disabledMods() with their reason; valid ones are kept
    // enabled, in directory-name order.
    void scan(const std::string& modsDir, Logger& log);

    // Applies all enabled mods to the pack, in scan order. Logs every
    // override and every conflict. Returns the number of applied mods.
    int apply(DataPack& pack, Logger& log);

    const std::vector<Mod>& mods() const { return mods_; }
    const std::vector<std::string>& disabled() const { return disabled_; }

   private:
    std::vector<Mod> mods_;
    std::vector<std::string> disabled_;
};

}  // namespace aow
