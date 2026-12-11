// game_data.cpp — Data-pack loader + validation. See game_data.h.
#include "game_data.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace aow {
namespace fs = std::filesystem;

void Logger::print() const {
    for (const auto& line : lines) {
        std::fputs(line.c_str(), stdout);
        std::fputc('\n', stdout);
    }
}

std::optional<std::string> Strings::text(const std::string& lang, int entry) const {
    auto it = byLang.find(lang);
    if (it == byLang.end()) return std::nullopt;
    auto jt = it->second.find(entry);
    if (jt == it->second.end()) return std::nullopt;
    return jt->second;
}

bool readJsonFile(const std::string& path, JsonValue& out, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return parseJson(ss.str(), out, error);
}

const JsonValue* jsonFind(const JsonValue& obj, const char* key) {
    return obj.find(key);
}

namespace {
// Safe accessors: missing keys yield the default instead of crashing.
// The loader reports a missing REQUIRED key separately where it matters.
int64_t getInt(const JsonValue& obj, const char* key, int64_t def) {
    const JsonValue* v = obj.find(key);
    return v ? v->asInt(def) : def;
}
std::string getStr(const JsonValue& obj, const char* key,
                   const std::string& def = "") {
    const JsonValue* v = obj.find(key);
    return v ? v->asString(def) : def;
}
bool getBool(const JsonValue& obj, const char* key, bool def) {
    const JsonValue* v = obj.find(key);
    return v ? v->asBool(def) : def;
}
}  // namespace

namespace {

bool loadJson(const std::string& path, JsonValue& out, LoadReport& report,
              const std::string& what) {
    std::string err;
    if (!readJsonFile(path, out, err)) {
        report.errors.push_back(what + ": " + err);
        return false;
    }
    return true;
}

}  // namespace

bool DataPack::armyColor(int armySlot, uint32_t& dark, uint32_t& bright) const {
    // r.java table `a` (6 pairs {dark, bright}), matched by color name
    // because the table's index mapping to army slots is not yet traced.
    // Armies in slot order: Blue, Green, Black, Yellow, Red, White.
    static const uint32_t kPairs[6][2] = {
        {0x116900, 0x2DFF00},  // green
        {0x950000, 0xFF0000},  // red
        {0x003D83, 0x0069E1},  // blue
        {0x957E00, 0xFFD800},  // yellow
        {0x85AAD1, 0xFFFFFF},  // white-ish
        {0x372D3A, 0x7A6C80},  // black-ish
    };
    if (armySlot < 0 || armySlot >= static_cast<int>(armies.size())) return false;
    const std::string& name = armies[static_cast<size_t>(armySlot)].name;
    int pair = -1;
    if (name.find("Blue") != std::string::npos) pair = 2;
    if (name.find("Green") != std::string::npos) pair = 0;
    if (name.find("Black") != std::string::npos) pair = 5;
    if (name.find("Yellow") != std::string::npos) pair = 3;
    if (name.find("Red") != std::string::npos) pair = 1;
    if (name.find("White") != std::string::npos) pair = 4;
    if (pair < 0) return false;
    dark = kPairs[pair][0];
    bright = kPairs[pair][1];
    return true;
}

bool parseCheatEffectSpec(const JsonValue& spec, CheatEffectSpec& out,
                          std::string& error) {
    out = CheatEffectSpec{};
    out.kind = getStr(spec, "kind", "none");
    out.flag = getStr(spec, "flag");
    out.count = static_cast<int>(getInt(spec, "count", 0));
    out.state = static_cast<int>(getInt(spec, "state", -1));
    const std::string& k = out.kind;
    if (k != "none" && k != "toggle_flag" && k != "deal_cards" &&
        k != "toggle_rigged_dice" && k != "jump_to_state") {
        error = "unknown effect_spec kind '" + k + "'";
        return false;
    }
    if (k == "toggle_flag" && out.flag != "q") {
        error = "toggle_flag only supports flag \"q\"";
        return false;
    }
    if (k == "deal_cards" && out.count < 1) {
        error = "deal_cards needs count >= 1";
        return false;
    }
    if (k == "jump_to_state" && out.state != 138) {
        error = "jump_to_state only supports state 138 (ST_AI_TURN_SUMMARY)";
        return false;
    }
    return true;
}

std::string describeCheatEffect(const CheatEffectSpec& spec) {
    if (spec.kind == "toggle_flag") return "toggle_flag " + spec.flag;
    if (spec.kind == "deal_cards")
        return "deal_cards " + std::to_string(spec.count);
    if (spec.kind == "toggle_rigged_dice") return "toggle_rigged_dice";
    if (spec.kind == "jump_to_state")
        return "jump_to_state " + std::to_string(spec.state);
    return "none";
}

DataPack loadDataPack(const std::string& dir, LoadReport& report, Logger& log) {
    DataPack pack;
    pack.dataDir = dir;
    const std::string base = dir + "/";

    // ---- map.json ---------------------------------------------------------
    {
        JsonValue v;
        if (loadJson(base + "map.json", v, report, "map.json")) {
            const JsonValue* mapSec = jsonFind(v, "map");
            if (mapSec) {
                pack.map.width = static_cast<int>(getInt(*mapSec, "width", 0));
                pack.map.height = static_cast<int>(getInt(*mapSec, "height", 0));
                const JsonValue* sp = jsonFind(*mapSec, "scroll_params");
                if (sp) {
                    pack.map.scrollI = static_cast<int>(getInt(*sp, "i", 0));
                    pack.map.scrollJ = static_cast<int>(getInt(*sp, "j", 0));
                    pack.map.scrollK = static_cast<int>(getInt(*sp, "k", 0));
                }
            }
            if (pack.map.width != 2608 || pack.map.height != 1121) {
                report.warnings.push_back("map.json: unexpected map size " +
                                          std::to_string(pack.map.width) + "x" +
                                          std::to_string(pack.map.height) +
                                          " (expected 2608x1121)");
            }
            const JsonValue* conts = jsonFind(v, "continents");
            if (conts && conts->isArray()) {
                for (const auto& c : conts->array) {
                    Continent cont;
                    cont.id = static_cast<int>(getInt(c, "id", -1));
                    cont.nameEn = getStr(c, "name_en");
                    cont.stringEntry = static_cast<int>(getInt(c, "string_entry", -1));
                    const JsonValue* ts = jsonFind(c, "territories");
                    if (ts && ts->isArray()) {
                        for (const auto& t : ts->array)
                            cont.territories.push_back(static_cast<int>(t.asInt(-1)));
                    }
                    if (cont.id < 0 || cont.id > 5) {
                        report.errors.push_back("map.json: continent with bad id " +
                                                std::to_string(cont.id));
                    } else {
                        if (static_cast<int>(pack.map.continents.size()) <= cont.id)
                            pack.map.continents.resize(static_cast<size_t>(cont.id) + 1);
                        pack.map.continents[static_cast<size_t>(cont.id)] = cont;
                    }
                }
            } else {
                report.errors.push_back("map.json: missing 'continents' array");
            }
            const JsonValue* terrs = jsonFind(v, "territories");
            if (terrs && terrs->isArray()) {
                for (const auto& t : terrs->array) {
                    Territory terr;
                    terr.id = static_cast<int>(getInt(t, "id", -1));
                    terr.nameEn = getStr(t, "name_en");
                    terr.stringEntry = static_cast<int>(getInt(t, "string_entry", -1));
                    terr.continent = static_cast<int>(getInt(t, "continent", -1));
                    terr.z = static_cast<int>(getInt(t, "z", 0));
                    const JsonValue* pos = jsonFind(t, "pos");
                    if (pos) {
                        terr.posX = static_cast<int>(getInt(*pos, "x", 0));
                        terr.posY = static_cast<int>(getInt(*pos, "y", 0));
                    }
                    const JsonValue* badge = jsonFind(t, "badge");
                    if (badge) {
                        terr.badgeX = static_cast<int>(getInt(*badge, "x", 0));
                        terr.badgeY = static_cast<int>(getInt(*badge, "y", 0));
                    }
                    const JsonValue* nb = jsonFind(t, "neighbors");
                    if (nb && nb->isArray()) {
                        for (const auto& n : nb->array)
                            terr.neighbors.push_back(static_cast<int>(n.asInt(-1)));
                    }
                    if (terr.id < 0 || terr.id > 41) {
                        report.errors.push_back("map.json: territory with bad id " +
                                                std::to_string(terr.id));
                    } else {
                        if (static_cast<int>(pack.map.territories.size()) <= terr.id)
                            pack.map.territories.resize(static_cast<size_t>(terr.id) + 1);
                        pack.map.territories[static_cast<size_t>(terr.id)] = terr;
                    }
                }
            } else {
                report.errors.push_back("map.json: missing 'territories' array");
            }
            const JsonValue* mk = jsonFind(v, "markers_187");
            if (mk && mk->isArray()) {
                for (const auto& m : mk->array) {
                    MapMarker marker;
                    marker.x = static_cast<int>(getInt(m, "x", 0));
                    marker.y = static_cast<int>(getInt(m, "y", 0));
                    pack.map.markers.push_back(marker);
                }
            }
            const JsonValue* ms = jsonFind(v, "marker_sprites_o_e");
            if (ms && ms->isArray()) {
                for (const auto& s : ms->array)
                    pack.map.markerSprites.push_back(static_cast<int>(s.asInt(-1)));
            }
            const JsonValue* mf = jsonFind(v, "marker_frames_o_f");
            if (mf && mf->isArray()) {
                for (const auto& f : mf->array)
                    pack.map.markerFrames.push_back(static_cast<int>(f.asInt(-1)));
            }
            // Validation: counts, contiguity, adjacency symmetry.
            report.territories = static_cast<int>(pack.map.territories.size());
            report.continents = static_cast<int>(pack.map.continents.size());
            if (pack.map.territories.size() != 42) {
                report.errors.push_back("map.json: expected 42 territories, got " +
                                        std::to_string(pack.map.territories.size()));
            }
            if (pack.map.continents.size() != 6) {
                report.errors.push_back("map.json: expected 6 continents, got " +
                                        std::to_string(pack.map.continents.size()));
            }
            static const int kContinentSizes[6] = {4, 9, 6, 7, 4, 12};
            for (size_t c = 0; c < pack.map.continents.size(); ++c) {
                const auto& cont = pack.map.continents[c];
                if (static_cast<int>(cont.territories.size()) != kContinentSizes[c]) {
                    report.errors.push_back(
                        "map.json: continent " + std::to_string(c) + " lists " +
                        std::to_string(cont.territories.size()) + " territories, expected " +
                        std::to_string(kContinentSizes[c]));
                }
                for (int tid : cont.territories) {
                    if (tid < 0 || tid >= static_cast<int>(pack.map.territories.size()) ||
                        pack.map.territories[static_cast<size_t>(tid)].continent !=
                            static_cast<int>(c)) {
                        report.errors.push_back("map.json: continent " + std::to_string(c) +
                                                " lists territory " + std::to_string(tid) +
                                                " whose continent field disagrees");
                    }
                }
            }
            pack.map.adjacency.assign(pack.map.territories.size(), {});
            int edges = 0;
            for (const auto& t : pack.map.territories) {
                for (int nb : t.neighbors) {
                    if (nb < 0 || nb >= static_cast<int>(pack.map.territories.size())) {
                        report.errors.push_back("map.json: territory " +
                                                std::to_string(t.id) + " (" + t.nameEn +
                                                ") has out-of-range neighbor " +
                                                std::to_string(nb));
                        continue;
                    }
                    pack.map.adjacency[static_cast<size_t>(t.id)].push_back(nb);
                    if (nb > t.id) ++edges;  // count each undirected edge once
                    const auto& back = pack.map.territories[static_cast<size_t>(nb)].neighbors;
                    if (std::find(back.begin(), back.end(), t.id) == back.end()) {
                        report.errors.push_back("map.json: adjacency not symmetric: " +
                                                std::to_string(t.id) + " lists " +
                                                std::to_string(nb) + " but not vice versa");
                    }
                }
            }
            report.edges = edges;
            if (edges != 79) {
                report.warnings.push_back("map.json: edge count is " +
                                          std::to_string(edges) + " (expected 79)");
            }
            if (pack.map.markers.size() != 57) {
                report.warnings.push_back("map.json: markers_187 has " +
                                          std::to_string(pack.map.markers.size()) +
                                          " entries (expected 57)");
            }
            if (pack.map.markerSprites.size() != 56 || pack.map.markerFrames.size() != 56) {
                report.warnings.push_back(
                    "map.json: marker sprite/frame arrays are " +
                    std::to_string(pack.map.markerSprites.size()) + "/" +
                    std::to_string(pack.map.markerFrames.size()) +
                    " (expected 56/56 — the 57th marker is never read, see findings §5)");
            }
        }
    }

    // ---- strings.json (needed before leaders/armies text checks) ---------
    {
        JsonValue v;
        if (loadJson(base + "strings.json", v, report, "strings.json")) {
            static const char* kLangs[7] = {"en", "fr", "it", "de", "es", "pt", "ptbr"};
            for (const char* lang : kLangs) {
                const JsonValue* table = jsonFind(v, lang);
                if (!table || !table->isObject()) {
                    report.errors.push_back(std::string("strings.json: missing language '") +
                                            lang + "'");
                    continue;
                }
                int empty = 0;
                for (const auto& kv : table->object) {
                    int entry = 0;
                    try {
                        entry = std::stoi(kv.first);
                    } catch (...) {
                        report.errors.push_back("strings.json: non-numeric entry key '" +
                                                kv.first + "' in '" + lang + "'");
                        continue;
                    }
                    if (kv.second.isNull()) {
                        pack.strings.byLang[lang][entry] = std::nullopt;
                        ++empty;
                    } else if (kv.second.isString()) {
                        pack.strings.byLang[lang][entry] = kv.second.str;
                    } else {
                        report.errors.push_back("strings.json: entry " + kv.first + " in '" +
                                                lang + "' is not a string or null");
                    }
                }
                report.stringEntries += static_cast<int>(table->object.size());
                if (table->object.size() != 305) {
                    report.warnings.push_back(std::string("strings.json: language '") + lang +
                                              "' has " +
                                              std::to_string(table->object.size()) +
                                              " entries (expected 305)");
                }
                if (empty > 0) log.info(std::string("strings.json: '") + lang + "' has " +
                                        std::to_string(empty) + " empty entries (legal)");
            }
        }
    }

    auto checkStringEntry = [&](int entry, const std::string& where) {
        if (entry < 0) {
            report.errors.push_back(where + ": negative string entry");
            return;
        }
        // Resource ids carry the aggregate bit (0x20000000) and the
        // language byte (0xFF = active language); the entry inside the
        // aggregate is the low 15 bits (h.X / decodeResourceId). Plain
        // entry numbers (leaders/armies) pass through unchanged.
        int decoded = (entry & 0x20000000) != 0 ? (entry & 0x7FFF) : entry;
        auto text = pack.strings.text("en", decoded);
        if (!text.has_value()) {
            report.warnings.push_back(where + ": string entry " + std::to_string(entry) +
                                      " (decoded " + std::to_string(decoded) +
                                      ") not found in strings.json (en)");
        }
    };

    // ---- leaders.json ------------------------------------------------------
    {
        JsonValue v;
        if (loadJson(base + "leaders.json", v, report, "leaders.json")) {
            if (!v.isArray() || v.array.size() != 6) {
                report.errors.push_back("leaders.json: expected an array of 6 leaders");
            } else {
                for (const auto& item : v.array) {
                    Leader leader;
                    leader.slot = static_cast<int>(getInt(item, "slot", -1));
                    leader.nameId = static_cast<int>(getInt(item, "name_id", -1));
                    leader.stringEntry =
                        static_cast<int>(getInt(item, "string_entry", -1));
                    leader.name = getStr(item, "name");
                    const JsonValue* names = jsonFind(item, "names_by_lang");
                    if (names && names->isObject()) {
                        for (const auto& kv : names->object)
                            leader.namesByLang[kv.first] = kv.second.asString();
                    }
                    const JsonValue* portrait = jsonFind(item, "portrait");
                    if (portrait) leader.portraitFile = getStr(*portrait, "file");
                    const JsonValue* standing = jsonFind(item, "portrait_standing");
                    if (standing)
                        leader.portraitStandingFile = getStr(*standing, "file");
                    if (leader.slot < 0 || leader.slot > 5) {
                        report.errors.push_back("leaders.json: leader with bad slot " +
                                                std::to_string(leader.slot));
                        continue;
                    }
                    if (static_cast<int>(pack.leaders.size()) <= leader.slot)
                        pack.leaders.resize(static_cast<size_t>(leader.slot) + 1);
                    pack.leaders[static_cast<size_t>(leader.slot)] = leader;
                    checkStringEntry(leader.stringEntry,
                                     "leaders.json slot " + std::to_string(leader.slot));
                    for (const std::string& f :
                         {leader.portraitFile, leader.portraitStandingFile}) {
                        if (f.empty()) {
                            report.errors.push_back("leaders.json slot " +
                                                    std::to_string(leader.slot) +
                                                    ": missing portrait file field");
                        } else if (!fs::exists(base + f)) {
                            report.errors.push_back("leaders.json slot " +
                                                    std::to_string(leader.slot) +
                                                    ": portrait file not found: " + f);
                        }
                    }
                }
            }
            report.leaders = static_cast<int>(pack.leaders.size());
        }
    }

    // ---- armies.json -------------------------------------------------------
    {
        JsonValue v;
        if (loadJson(base + "armies.json", v, report, "armies.json")) {
            if (!v.isArray() || v.array.size() != 6) {
                report.errors.push_back("armies.json: expected an array of 6 armies");
            } else {
                for (const auto& item : v.array) {
                    Army army;
                    army.slot = static_cast<int>(getInt(item, "slot", -1));
                    army.nameId = static_cast<int>(getInt(item, "name_id", -1));
                    army.stringEntry =
                        static_cast<int>(getInt(item, "string_entry", -1));
                    army.name = getStr(item, "name");
                    const JsonValue* names = jsonFind(item, "names_by_lang");
                    if (names && names->isObject()) {
                        for (const auto& kv : names->object)
                            army.namesByLang[kv.first] = kv.second.asString();
                    }
                    if (jsonFind(item, "color_rgb") &&
                        !jsonFind(item, "color_rgb")->isNull()) {
                        report.warnings.push_back("armies.json slot " +
                                                  std::to_string(army.slot) +
                                                  ": color_rgb is set (expected null)");
                    }
                    if (army.slot < 0 || army.slot > 5) {
                        report.errors.push_back("armies.json: army with bad slot " +
                                                std::to_string(army.slot));
                        continue;
                    }
                    if (static_cast<int>(pack.armies.size()) <= army.slot)
                        pack.armies.resize(static_cast<size_t>(army.slot) + 1);
                    pack.armies[static_cast<size_t>(army.slot)] = army;
                    checkStringEntry(army.stringEntry,
                                     "armies.json slot " + std::to_string(army.slot));
                }
            }
            report.armies = static_cast<int>(pack.armies.size());
        }
    }

    // ---- rules.json --------------------------------------------------------
    {
        JsonValue v;
        if (loadJson(base + "rules.json", v, report, "rules.json")) {
            const JsonValue* dice = jsonFind(v, "dice");
            if (dice) {
                pack.rules.diceFaces = static_cast<int>(getInt(*dice, "faces", 6));
                pack.rules.attackerDice = getStr(*dice, "attacker_dice");
                pack.rules.defenderDice = getStr(*dice, "defender_dice");
                if (pack.rules.diceFaces != 6) {
                    report.errors.push_back("rules.json: dice faces != 6");
                }
            }
            const JsonValue* reinf = jsonFind(v, "reinforcement");
            if (reinf) {
                pack.rules.reinforcementBase = getStr(*reinf, "base");
                const JsonValue* bonus = jsonFind(*reinf, "continent_bonus");
                if (bonus && bonus->isObject()) {
                    for (const auto& kv : bonus->object) {
                        int cont = 0;
                        try {
                            cont = std::stoi(kv.first);
                        } catch (...) {
                            report.errors.push_back(
                                "rules.json: bad continent key '" + kv.first + "'");
                            continue;
                        }
                        pack.rules.continentBonus[cont] =
                            static_cast<int>(kv.second.asInt(0));
                    }
                }
                if (pack.rules.continentBonus.size() != 6) {
                    report.errors.push_back(
                        "rules.json: continent_bonus must have 6 entries");
                }
            }
            const JsonValue* cards = jsonFind(v, "cards");
            if (cards) {
                pack.rules.cardHandLimit =
                    static_cast<int>(getInt(*cards, "hand_limit", 5));
                const JsonValue* seq = jsonFind(*cards, "trade_in_sequence");
                if (seq && seq->isArray()) {
                    for (const auto& n : seq->array)
                        pack.rules.cardTradeSequence.push_back(static_cast<int>(n.asInt(0)));
                }
                pack.rules.cardSetRule = getStr(*cards, "set_rule");
            }
            const JsonValue* wins = jsonFind(v, "win_objectives");
            if (wins && wins->isArray()) {
                for (const auto& w : wins->array) {
                    WinObjective obj;
                    obj.objective = static_cast<int>(getInt(w, "objective", -1));
                    obj.type = getStr(w, "type");
                    obj.eliminatesArmySlot = static_cast<int>(
                        getInt(w, "eliminates_player_with_army_slot", -1));
                    obj.displayNamesArmySlot = static_cast<int>(
                        getInt(w, "display_text_names_army_slot", -1));
                    obj.textId = static_cast<int>(getInt(w, "text_id", -1));
                    obj.textEn = getStr(w, "text_en");
                    pack.rules.winObjectives.push_back(obj);
                    checkStringEntry(obj.textId,
                                     "rules.json win_objective " +
                                         std::to_string(obj.objective));
                }
            }
            const JsonValue* def = jsonFind(v, "defaults");
            if (def) {
                pack.rules.defaultPlayers =
                    static_cast<int>(getInt(*def, "players", 3));
                pack.rules.defaultHumanPlayers =
                    static_cast<int>(getInt(*def, "human_players", 2));
                pack.rules.defaultDifficulty =
                    static_cast<int>(getInt(*def, "difficulty_E", 0));
                pack.rules.defaultMultiplayer = getBool(*def, "multiplayer_H", false);
                if (pack.rules.defaultPlayers < 1 || pack.rules.defaultPlayers > 6) {
                    report.errors.push_back("rules.json: defaults.players out of range");
                }
            }
            const JsonValue* ai = jsonFind(v, "ai");
            if (ai) {
                const JsonValue* pct = jsonFind(*ai, "auto_resolve_win_pct_by_difficulty_E");
                if (pct && pct->isArray()) {
                    for (const auto& n : pct->array)
                        pack.rules.autoResolveWinPct.push_back(static_cast<int>(n.asInt(0)));
                }
            }
            const JsonValue* todo = jsonFind(v, "_todo");
            if (todo && todo->isArray()) {
                for (const auto& t : todo->array) pack.rules.todo.push_back(t.asString());
            }
            pack.rules.mergedRules = v;  // keep the full document for mods
        }
    }

    // ---- cheats.json -------------------------------------------------------
    {
        JsonValue v;
        if (loadJson(base + "cheats.json", v, report, "cheats.json")) {
            const JsonValue* arr = jsonFind(v, "cheats");
            if (arr && arr->isArray()) {
                for (const auto& item : arr->array) {
                    Cheat cheat;
                    cheat.id = static_cast<int>(getInt(item, "id", -1));
                    const JsonValue* keys = jsonFind(item, "keys");
                    if (keys && keys->isArray()) {
                        for (const auto& k : keys->array)
                            cheat.keys.push_back(static_cast<int>(k.asInt(0)));
                    }
                    cheat.trigger = getStr(item, "trigger");
                    cheat.effect = getStr(item, "effect");
                    cheat.effectStatus = getStr(item, "effect_status");
                    cheat.detail = getStr(item, "detail");
                    // effect_spec: machine-readable engine effect (Fase 2b).
                    // Absent -> kind "none" (detector-only, log on fire).
                    const JsonValue* spec = jsonFind(item, "effect_spec");
                    if (spec) {
                        if (!spec->isObject()) {
                            report.errors.push_back(
                                "cheats.json: cheat " +
                                std::to_string(cheat.id) +
                                " effect_spec must be an object");
                        } else {
                            std::string specErr;
                            if (!parseCheatEffectSpec(*spec, cheat.effectSpec,
                                                      specErr)) {
                                report.errors.push_back(
                                    "cheats.json: cheat " +
                                    std::to_string(cheat.id) + " " + specErr);
                            }
                        }
                    }
                    if (cheat.keys.size() != 3) {
                        report.errors.push_back("cheats.json: cheat " +
                                                std::to_string(cheat.id) +
                                                " must have exactly 3 keys");
                    }
                    if (cheat.id < 0 || cheat.id > 2) {
                        report.errors.push_back("cheats.json: cheat with bad id " +
                                                std::to_string(cheat.id));
                        continue;
                    }
                    if (static_cast<int>(pack.cheats.size()) <= cheat.id)
                        pack.cheats.resize(static_cast<size_t>(cheat.id) + 1);
                    pack.cheats[static_cast<size_t>(cheat.id)] = cheat;
                }
            }
            if (pack.cheats.size() != 3) {
                report.errors.push_back("cheats.json: expected 3 cheats, got " +
                                        std::to_string(pack.cheats.size()));
            }
        }
    }

    // ---- sprites/ + audio/ inventory --------------------------------------
    {
        std::error_code ec;
        for (const auto& entry :
             fs::recursive_directory_iterator(base + "sprites", ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".png") {
                pack.spriteFiles.push_back(
                    fs::relative(entry.path(), base).string());
            }
        }
        for (const auto& entry : fs::directory_iterator(base + "audio", ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".mid") {
                pack.audioFiles.push_back(fs::relative(entry.path(), base).string());
            }
        }
        std::sort(pack.spriteFiles.begin(), pack.spriteFiles.end());
        std::sort(pack.audioFiles.begin(), pack.audioFiles.end());
        report.sprites = static_cast<int>(pack.spriteFiles.size());
        report.audioFiles = static_cast<int>(pack.audioFiles.size());
        if (pack.spriteFiles.size() != 535) {
            report.warnings.push_back("sprites/: found " +
                                      std::to_string(pack.spriteFiles.size()) +
                                      " PNGs (expected 535)");
        }
        if (pack.audioFiles.size() != 13) {
            report.warnings.push_back("audio/: found " +
                                      std::to_string(pack.audioFiles.size()) +
                                      " MIDI files (expected 13)");
        }
    }

    if (report.ok()) {
        log.info("data pack loaded: " + std::to_string(report.territories) +
                 " territories, " + std::to_string(report.continents) + " continents, " +
                 std::to_string(report.edges) + " edges, " +
                 std::to_string(report.leaders) + " leaders, " +
                 std::to_string(report.armies) + " armies, " +
                 std::to_string(report.stringEntries) + " strings, " +
                 std::to_string(report.sprites) + " sprites, " +
                 std::to_string(report.audioFiles) + " MIDI files");
    } else {
        log.error("data pack FAILED validation with " +
                  std::to_string(report.errors.size()) + " error(s)");
    }
    for (const auto& w : report.warnings) log.warn(w);
    for (const auto& e : report.errors) log.error(e);
    return pack;
}

}  // namespace aow
