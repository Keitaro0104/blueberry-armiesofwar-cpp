// game_data.h — Data-pack loader (data/ from tools/glu2pack.py) + validation.
//
// The loader reads the open data pack produced by the Fase 1 converter and
// validates every cross-reference. A missing reference is an ERROR in the
// report (the load fails); a suspicious-but-tolerable value is a WARNING.
// Nothing is ever silently dropped or defaulted: if the data is wrong,
// the caller sees exactly which file, id, and reason.
//
// Data layout (see data/README.md — generated, do not publish):
//   map.json       42 territories, 6 continents, 57 markers, header
//   leaders.json   6 leaders (slot, name_id, string_entry, names, portraits)
//   armies.json    6 armies (slot, name_id, string_entry, names; color null)
//   strings.json   7 languages x 305 entries (entry id -> text or null)
//   rules.json     dice, reinforcement, cards, win objectives, defaults, ai
//   cheats.json    3 cheat codes (q.java) with verified effects
//   sprites/       535 PNGs (per-aggregate dirs + leaders/ + raw/)
//   audio/         13 standard MIDI files
//
// Army colors: armies.json has color_rgb null (TODO in the data). The
// colors DO exist in the decompile — r.java's static table `a` holds 6
// color pairs {dark, bright}: green (#116900/#2DFF00), red (#950000/
// #FF0000), blue (#003D83/#0069E1), yellow (#957E00/#FFD800), white
// (#85AAD1/#FFFFFF), black (#372D3A/#7A6C80). The table is indexed by an
// owner index whose mapping to army slots is NOT yet traced, so the
// renderer matches pairs to armies BY COLOR NAME (green pair -> Green
// Army, etc.) and documents the assumption. If the original order
// differs, badge colors are permuted, not wrong in value. See BUILD.md.
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "json.h"

namespace aow {

// --- Logging ---------------------------------------------------------------
struct Logger {
    std::vector<std::string> lines;
    void info(const std::string& msg) { lines.push_back("[INFO] " + msg); }
    void warn(const std::string& msg) { lines.push_back("[WARN] " + msg); }
    void error(const std::string& msg) { lines.push_back("[ERROR] " + msg); }
    void mod(const std::string& msg) { lines.push_back("MOD: " + msg); }
    void print() const;
};

// --- Data structures -------------------------------------------------------
struct Territory {
    int id = -1;
    std::string nameEn;
    int stringEntry = -1;
    int continent = -1;
    int z = 0;  // type byte 0-3 (meaning unmapped)
    int posX = 0, posY = 0;      // widget position (2608x1121 map space)
    int badgeX = 0, badgeY = 0;  // badge position (badge space, see note)
    std::vector<int> neighbors;  // adjacency (r.j[])
};

struct Continent {
    int id = -1;
    std::string nameEn;
    int stringEntry = -1;
    std::vector<int> territories;  // territory ids (o.c sizes {4,9,6,7,4,12})
};

struct MapMarker {
    int x = 0, y = 0;
};

struct MapData {
    int width = 0, height = 0;  // 2608 x 1121 (187.glu header)
    int scrollI = 0, scrollJ = 0, scrollK = 0;
    std::vector<Continent> continents;    // index = id
    std::vector<Territory> territories;   // index = id
    std::vector<MapMarker> markers;       // markers_187 (57; see note)
    std::vector<int> markerSprites;       // o.e (56; 57th marker unread)
    std::vector<int> markerFrames;        // o.f (56)
    std::vector<std::vector<int>> adjacency;  // [territory] -> neighbors
};

struct Leader {
    int slot = -1;
    int nameId = -1;
    int stringEntry = -1;
    std::string name;
    std::map<std::string, std::string> namesByLang;  // en/fr/it/de/es/pt/ptbr
    std::string portraitFile;          // e.g. sprites/leaders/mcarthur.png
    std::string portraitStandingFile;  // e.g. sprites/leaders/mcarthur_standing.png
};

struct Army {
    int slot = -1;
    int nameId = -1;
    int stringEntry = -1;
    std::string name;
    std::map<std::string, std::string> namesByLang;
    // color_rgb is null in the data pack; see the header note above.
};

struct WinObjective {
    int objective = -1;
    std::string type;  // "eliminate_player" (cases 0-5) etc.
    int eliminatesArmySlot = -1;
    int displayNamesArmySlot = -1;
    int textId = -1;
    std::string textEn;
};

struct Rules {
    int diceFaces = 6;
    std::string attackerDice;  // "min(attacker_units - 1, 3)"
    std::string defenderDice;  // "min(defender_units, 3)"
    std::string reinforcementBase;  // "max(territories_owned / 2, 3)"
    std::map<int, int> continentBonus;  // continent -> bonus
    int cardHandLimit = 5;
    std::vector<int> cardTradeSequence;  // [4, 6, 8, 10, 12, 15, 25, 30, 35]
    std::string cardSetRule;
    std::vector<WinObjective> winObjectives;
    int defaultPlayers = 3;
    int defaultHumanPlayers = 2;
    int defaultDifficulty = 0;
    bool defaultMultiplayer = false;
    std::vector<int> autoResolveWinPct;  // [37, 42, 48] per difficulty
    std::vector<std::string> todo;       // unmapped rules (never guessed)
    // Full rules document (base rules.json + mod merges). The struct fields
    // above are the parsed live view; this document keeps every other
    // override (dice formulas, card tables, ...) for Fase 2b to read.
    JsonValue mergedRules;
};

// Machine-readable engine effect for a cheat code (Fase 2b), parsed from
// the "effect_spec" object in cheats.json. "effect" stays the
// human-readable description; this is what the engine executes.
//
//   kind "none": detector-only; firing only logs (default when the
//     object is absent -- a mod-added cheat with no effect yet).
//   kind "toggle_flag", flag "q": flip the h.q flag (cheat 0, q.java).
//     The flag itself does nothing until the skip key is pressed during
//     an AI turn (az(), h.java:5444): q=true jumps to state 138
//     (ST_AI_TURN_SUMMARY), q=false fast-forwards the AI turn.
//   kind "deal_cards", count N: deal N cards to the current player
//     (h.o x N, h.java:8143; cheat 1 deals 5).
//   kind "toggle_rigged_dice": flip the gg flag (h.M/h.O, h.java:9351/
//     9361; cheat 2). While set, attacker dice are always 6 and
//     defender dice 0-4 (h.i, h.java:9083-9120).
//   kind "jump_to_state", state S: jump the state machine to S when the
//     code fires. Only state 138 (ST_AI_TURN_SUMMARY) is supported,
//     and only during an AI turn -- the same restriction az() applies
//     to cheat 0 (h.java:5444: the q branch runs only when g() is false
//     and ed is not 138/199/200); firing it on a human turn is ignored
//     and logged. This is the template mod cheats use to express a
//     state jump: {"kind": "jump_to_state", "state": 138}.
struct CheatEffectSpec {
    std::string kind = "none";  // none|toggle_flag|deal_cards|
                                // toggle_rigged_dice|jump_to_state
    std::string flag;           // toggle_flag: engine flag name ("q")
    int count = 0;              // deal_cards: how many cards
    int state = -1;             // jump_to_state: target state number
};

// Parse + validate an effect_spec object. Returns false + error text when
// the kind is unknown or its fields are missing/out of range.
bool parseCheatEffectSpec(const JsonValue& spec, CheatEffectSpec& out,
                          std::string& error);
// One-line human-readable description of a parsed spec (for logs).
std::string describeCheatEffect(const CheatEffectSpec& spec);

struct Cheat {
    int id = -1;
    std::vector<int> keys;  // raw Glu key-state mask bits
    std::string trigger;
    std::string effect;
    std::string effectStatus;  // VERIFIED / PARTIAL
    std::string detail;
    CheatEffectSpec effectSpec;  // machine-readable effect (Fase 2b)
};

struct Strings {
    // language -> (string entry -> text; nullopt = empty entry in the
    // aggregate, which is legal: each language has 3-4 empty entries).
    std::map<std::string, std::map<int, std::optional<std::string>>> byLang;
    std::optional<std::string> text(const std::string& lang, int entry) const;
};

struct DataPack {
    std::string dataDir;
    MapData map;
    std::vector<Leader> leaders;  // index = slot
    std::vector<Army> armies;     // index = slot
    Rules rules;
    std::vector<Cheat> cheats;  // index = id
    Strings strings;
    std::vector<std::string> spriteFiles;  // relative paths under dataDir
    std::vector<std::string> audioFiles;   // relative paths under dataDir

    // Army color pair {dark, bright} from r.java table `a`, matched by
    // color name (see the header note). Returns false if no match.
    bool armyColor(int armySlot, uint32_t& dark, uint32_t& bright) const;
};

struct LoadReport {
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    // Counters for the summary line.
    int territories = 0, continents = 0, leaders = 0, armies = 0;
    int stringEntries = 0, sprites = 0, audioFiles = 0, edges = 0;
    bool ok() const { return errors.empty(); }
};

// Loads and validates the whole data pack. `dir` is the data/ directory.
// All problems land in `report`; `log` gets the human-readable trace.
DataPack loadDataPack(const std::string& dir, LoadReport& report, Logger& log);

// Helpers exposed for the mod loader and the tests.
bool readJsonFile(const std::string& path, JsonValue& out, std::string& error);
const JsonValue* jsonFind(const JsonValue& obj, const char* key);

}  // namespace aow
