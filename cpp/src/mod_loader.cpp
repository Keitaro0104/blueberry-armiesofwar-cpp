// mod_loader.cpp — REWRITE-DESIGN.md §4. See mod_loader.h.
#include "mod_loader.h"

#include <algorithm>
#include <filesystem>
#include <set>

namespace aow {
namespace fs = std::filesystem;

namespace {

// Tracks who overrode what, for conflict logging.
struct OverrideTracker {
    std::map<std::string, std::string> byKey;  // "leaders:2:name" -> mod name
    // Returns the previous mod's name if this key was already overridden.
    std::string note(const std::string& key, const std::string& modName) {
        auto it = byKey.find(key);
        std::string prev;
        if (it != byKey.end()) prev = it->second;
        byKey[key] = modName;
        return prev;
    }
};

std::string quote(const std::string& s) {
    if (s.size() > 60) return "\"" + s.substr(0, 57) + "...\"";
    return "\"" + s + "\"";
}

bool parseModJson(const std::string& path, JsonValue& out, std::string& error) {
    return readJsonFile(path, out, error);
}

void applyLeaders(Mod& mod, DataPack& pack, Logger& log, OverrideTracker& seen) {
    if (!mod.leaders.isArray()) return;
    for (const auto& item : mod.leaders.array) {
        const JsonValue* slotV = jsonFind(item, "slot");
        if (!slotV) {
            log.mod(mod.manifest.name + ": leaders entry without slot — skipped");
            continue;
        }
        int slot = static_cast<int>(slotV->asInt(-1));
        if (slot < 0 || slot >= static_cast<int>(pack.leaders.size())) {
            log.mod(mod.manifest.name + ": leaders slot " + std::to_string(slot) +
                    " out of range — skipped");
            continue;
        }
        Leader& leader = pack.leaders[static_cast<size_t>(slot)];
        const JsonValue* name = jsonFind(item, "name");
        if (name && name->isString()) {
            std::string key = "leaders:" + std::to_string(slot) + ":name";
            std::string prev = seen.note(key, mod.manifest.name);
            if (!prev.empty()) {
                log.mod("conflict: " + mod.manifest.name + " overrides " + prev + " on " +
                        key);
            }
            log.mod(mod.manifest.name + " leaders slot " + std::to_string(slot) + ": " +
                    quote(leader.name) + " -> " + quote(name->str));
            leader.name = name->str;
        }
        const JsonValue* names = jsonFind(item, "names_by_lang");
        if (names && names->isObject()) {
            for (const auto& kv : names->object) {
                if (!kv.second.isString()) continue;
                std::string key = "leaders:" + std::to_string(slot) + ":name:" + kv.first;
                std::string prev = seen.note(key, mod.manifest.name);
                if (!prev.empty()) {
                    log.mod("conflict: " + mod.manifest.name + " overrides " + prev +
                            " on " + key);
                }
                auto old = leader.namesByLang.find(kv.first);
                std::string oldText = old == leader.namesByLang.end() ? "<unset>" : old->second;
                log.mod(mod.manifest.name + " leaders slot " + std::to_string(slot) +
                        " name[" + kv.first + "]: " + quote(oldText) + " -> " +
                        quote(kv.second.str));
                leader.namesByLang[kv.first] = kv.second.str;
            }
        }
        const JsonValue* portrait = jsonFind(item, "portrait");
        if (portrait) {
            const JsonValue* file = jsonFind(*portrait, "file");
            if (file && file->isString()) {
                std::string key = "leaders:" + std::to_string(slot) + ":portrait";
                std::string prev = seen.note(key, mod.manifest.name);
                if (!prev.empty()) {
                    log.mod("conflict: " + mod.manifest.name + " overrides " + prev +
                            " on " + key);
                }
                log.mod(mod.manifest.name + " leaders slot " + std::to_string(slot) +
                        " portrait: " + quote(leader.portraitFile) + " -> " +
                        quote(file->str));
                leader.portraitFile = file->str;
            }
        }
        const JsonValue* standing = jsonFind(item, "portrait_standing");
        if (standing) {
            const JsonValue* file = jsonFind(*standing, "file");
            if (file && file->isString()) {
                log.mod(mod.manifest.name + " leaders slot " + std::to_string(slot) +
                        " portrait_standing: " + quote(leader.portraitStandingFile) +
                        " -> " + quote(file->str));
                leader.portraitStandingFile = file->str;
            }
        }
    }
}

void applyStrings(Mod& mod, DataPack& pack, Logger& log, OverrideTracker& seen) {
    if (!mod.strings.isObject()) return;
    for (const auto& langKv : mod.strings.object) {
        const std::string& lang = langKv.first;
        if (!langKv.second.isObject()) continue;
        if (pack.strings.byLang.find(lang) == pack.strings.byLang.end()) {
            log.mod(mod.manifest.name + ": strings language '" + lang +
                    "' is not in the base pack — skipped");
            continue;
        }
        for (const auto& entryKv : langKv.second.object) {
            int entry = 0;
            try {
                entry = std::stoi(entryKv.first);
            } catch (...) {
                log.mod(mod.manifest.name + ": strings key '" + entryKv.first +
                        "' is not a number — skipped");
                continue;
            }
            if (!entryKv.second.isString()) continue;
            std::string key = "strings:" + lang + ":" + std::to_string(entry);
            std::string prev = seen.note(key, mod.manifest.name);
            if (!prev.empty()) {
                log.mod("conflict: " + mod.manifest.name + " overrides " + prev + " on " +
                        key);
            }
            auto& table = pack.strings.byLang[lang];
            auto old = table.find(entry);
            std::string oldText = "<unset>";
            if (old != table.end() && old->second.has_value()) oldText = *old->second;
            log.mod(mod.manifest.name + " strings[" + lang + "][" +
                    std::to_string(entry) + "]: " + quote(oldText) + " -> " +
                    quote(entryKv.second.str));
            table[entry] = entryKv.second.str;
        }
    }
}

void mergeRulesObject(const JsonValue& from, JsonValue& into, const std::string& path,
                      Mod& mod, Logger& log, OverrideTracker& seen) {
    if (!from.isObject() || !into.isObject()) return;
    for (const auto& kv : from.object) {
        std::string key = path.empty() ? kv.first : path + "." + kv.first;
        auto it = std::find_if(into.object.begin(), into.object.end(),
                               [&](const auto& p) { return p.first == kv.first; });
        if (it != into.object.end() && it->second.isObject() && kv.second.isObject()) {
            mergeRulesObject(kv.second, it->second, key, mod, log, seen);
        } else {
            std::string prev = seen.note("rules:" + key, mod.manifest.name);
            if (!prev.empty()) {
                log.mod("conflict: " + mod.manifest.name + " overrides " + prev + " on rules:" +
                        key);
            }
            log.mod(mod.manifest.name + " rules " + key + " overridden");
            if (it != into.object.end()) {
                it->second = kv.second;
            } else {
                into.object.emplace_back(kv.first, kv.second);
            }
        }
    }
}

void applyRules(Mod& mod, DataPack& pack, Logger& log, OverrideTracker& seen) {
    if (!mod.rules.isObject()) return;
    // Merge the mod's rules.json into the pack's live rules document
    // (base rules.json + earlier mods). The struct fields the engine reads
    // today (continent bonus, defaults) are re-applied from the merged
    // document below; every other key is kept in the document for Fase 2b.
    mergeRulesObject(mod.rules, pack.rules.mergedRules, "", mod, log, seen);
    const JsonValue* reinf = jsonFind(pack.rules.mergedRules, "reinforcement");
    if (reinf) {
        const JsonValue* table = jsonFind(*reinf, "continent_bonus");
        if (table && table->isObject()) {
            for (const auto& kv : table->object) {
                try {
                    int cont = std::stoi(kv.first);
                    pack.rules.continentBonus[cont] =
                        static_cast<int>(kv.second.asInt(0));
                } catch (...) {
                }
            }
        }
    }
    const JsonValue* def = jsonFind(pack.rules.mergedRules, "defaults");
    if (def) {
        const JsonValue* p = jsonFind(*def, "players");
        if (p) pack.rules.defaultPlayers = static_cast<int>(p->asInt(3));
        const JsonValue* h = jsonFind(*def, "human_players");
        if (h) pack.rules.defaultHumanPlayers = static_cast<int>(h->asInt(2));
        const JsonValue* d = jsonFind(*def, "difficulty_E");
        if (d) pack.rules.defaultDifficulty = static_cast<int>(d->asInt(0));
    }
}

void applyMap(Mod& mod, DataPack& pack, Logger& log, OverrideTracker& seen) {
    if (!mod.map.isObject()) return;
    const JsonValue* terrs = jsonFind(mod.map, "territories");
    if (terrs && terrs->isArray()) {
        for (const auto& item : terrs->array) {
            const JsonValue* idV = jsonFind(item, "id");
            if (!idV) continue;
            int id = static_cast<int>(idV->asInt(-1));
            if (id < 0 || id >= static_cast<int>(pack.map.territories.size())) {
                log.mod(mod.manifest.name + ": map territory " + std::to_string(id) +
                        " out of range — skipped");
                continue;
            }
            Territory& t = pack.map.territories[static_cast<size_t>(id)];
            const JsonValue* name = jsonFind(item, "name_en");
            if (name && name->isString()) {
                std::string key = "map:" + std::to_string(id) + ":name_en";
                std::string prev = seen.note(key, mod.manifest.name);
                if (!prev.empty()) {
                    log.mod("conflict: " + mod.manifest.name + " overrides " + prev +
                            " on " + key);
                }
                log.mod(mod.manifest.name + " map territory " + std::to_string(id) +
                        ": " + quote(t.nameEn) + " -> " + quote(name->str));
                t.nameEn = name->str;
            }
            const JsonValue* nb = jsonFind(item, "neighbors");
            if (nb && nb->isArray()) {
                std::vector<int> newNb;
                bool bad = false;
                for (const auto& n : nb->array) {
                    int v = static_cast<int>(n.asInt(-1));
                    if (v < 0 || v >= static_cast<int>(pack.map.territories.size())) bad = true;
                    newNb.push_back(v);
                }
                if (bad) {
                    log.mod(mod.manifest.name + ": map territory " + std::to_string(id) +
                            " has out-of-range neighbors — skipped");
                } else {
                    log.mod(mod.manifest.name + " map territory " + std::to_string(id) +
                            " neighbors overridden (" + std::to_string(newNb.size()) +
                            " entries)");
                    t.neighbors = newNb;
                    pack.map.adjacency[static_cast<size_t>(id)] = newNb;
                }
            }
            const JsonValue* cont = jsonFind(item, "continent");
            if (cont) {
                int c = static_cast<int>(cont->asInt(-1));
                if (c < 0 || c > 5) {
                    log.mod(mod.manifest.name + ": map territory " + std::to_string(id) +
                            " has bad continent — skipped");
                } else {
                    log.mod(mod.manifest.name + " map territory " + std::to_string(id) +
                            " continent " + std::to_string(t.continent) + " -> " +
                            std::to_string(c));
                    t.continent = c;
                }
            }
        }
    }
    const JsonValue* conts = jsonFind(mod.map, "continents");
    if (conts && conts->isArray()) {
        for (const auto& item : conts->array) {
            const JsonValue* idV = jsonFind(item, "id");
            const JsonValue* bonus = jsonFind(item, "bonus");
            if (!idV || !bonus) continue;
            int id = static_cast<int>(idV->asInt(-1));
            if (id < 0 || id > 5) continue;
            int old = pack.rules.continentBonus[id];
            log.mod(mod.manifest.name + " map continent " + std::to_string(id) +
                    " bonus " + std::to_string(old) + " -> " +
                    std::to_string(static_cast<int>(bonus->asInt(old))));
            pack.rules.continentBonus[id] = static_cast<int>(bonus->asInt(old));
        }
    }
}

void applyCheats(Mod& mod, DataPack& pack, Logger& log, OverrideTracker& seen) {
    if (!mod.cheats.isObject()) return;
    const JsonValue* arr = jsonFind(mod.cheats, "cheats");
    if (!arr || !arr->isArray()) {
        log.mod(mod.manifest.name + ": cheats.json has no 'cheats' array — skipped");
        return;
    }
    for (const auto& item : arr->array) {
        const JsonValue* idV = jsonFind(item, "id");
        if (!idV || !idV->isNumber()) {
            log.mod(mod.manifest.name + ": cheats entry without id — skipped");
            continue;
        }
        int id = static_cast<int>(idV->asInt(-1));
        if (id < 0 || id > static_cast<int>(pack.cheats.size())) {
            log.mod(mod.manifest.name + ": cheats id " + std::to_string(id) +
                    " out of range (pack has " +
                    std::to_string(pack.cheats.size()) + ") — skipped");
            continue;
        }
        // Keys, when present, must be exactly 3 mask bits — same rule as
        // the base data/cheats.json loader.
        std::vector<int> keys;
        bool keysBad = false;
        const JsonValue* keysV = jsonFind(item, "keys");
        if (keysV) {
            if (!keysV->isArray() || keysV->array.size() != 3) {
                keysBad = true;
            } else {
                for (const auto& k : keysV->array) {
                    int m = static_cast<int>(k.asInt(0));
                    if (m <= 0) keysBad = true;
                    keys.push_back(m);
                }
            }
            if (keysBad) {
                log.mod(mod.manifest.name + ": cheats id " + std::to_string(id) +
                        " must have exactly 3 positive key masks — skipped");
                continue;
            }
        }
        bool isNew = id == static_cast<int>(pack.cheats.size());
        // effect_spec, when present, must be a valid object -- validated
        // BEFORE anything is applied so a bad spec skips the whole entry.
        CheatEffectSpec spec;
        bool hasSpec = false;
        const JsonValue* specV = jsonFind(item, "effect_spec");
        if (specV) {
            if (!specV->isObject()) {
                log.mod(mod.manifest.name + ": cheats id " + std::to_string(id) +
                        " effect_spec must be an object — skipped");
                continue;
            }
            std::string specErr;
            if (!parseCheatEffectSpec(*specV, spec, specErr)) {
                log.mod(mod.manifest.name + ": cheats id " + std::to_string(id) +
                        " effect_spec invalid (" + specErr + ") — skipped");
                continue;
            }
            hasSpec = true;
        }
        if (isNew) {
            if (!keysV) {
                log.mod(mod.manifest.name + ": new cheats id " + std::to_string(id) +
                        " has no keys — skipped");
                continue;
            }
            Cheat cheat;
            cheat.id = id;
            cheat.keys = keys;
            pack.cheats.push_back(cheat);
        }
        Cheat& cheat = pack.cheats[static_cast<size_t>(id)];
        auto overrideStr = [&](const char* field, std::string& target) {
            const JsonValue* v = jsonFind(item, field);
            if (v && v->isString()) {
                std::string key = "cheats:" + std::to_string(id) + ":" + field;
                std::string prev = seen.note(key, mod.manifest.name);
                if (!prev.empty()) {
                    log.mod("conflict: " + mod.manifest.name + " overrides " + prev +
                            " on " + key);
                }
                log.mod(mod.manifest.name + " cheats id " + std::to_string(id) + " " +
                        field + ": " + quote(target) + " -> " + quote(v->str));
                target = v->str;
            }
        };
        if (keysV && !isNew) {
            std::string key = "cheats:" + std::to_string(id) + ":keys";
            std::string prev = seen.note(key, mod.manifest.name);
            if (!prev.empty()) {
                log.mod("conflict: " + mod.manifest.name + " overrides " + prev +
                        " on " + key);
            }
            std::string oldKeys;
            for (int m : cheat.keys) oldKeys += std::to_string(m) + " ";
            std::string newKeys;
            for (int m : keys) newKeys += std::to_string(m) + " ";
            log.mod(mod.manifest.name + " cheats id " + std::to_string(id) +
                    " keys: [" + oldKeys + "] -> [" + newKeys + "]");
            cheat.keys = keys;
        }
        overrideStr("trigger", cheat.trigger);
        overrideStr("effect", cheat.effect);
        overrideStr("effect_status", cheat.effectStatus);
        overrideStr("detail", cheat.detail);
        if (hasSpec) {
            std::string key = "cheats:" + std::to_string(id) + ":effect_spec";
            std::string prev = seen.note(key, mod.manifest.name);
            if (!prev.empty()) {
                log.mod("conflict: " + mod.manifest.name + " overrides " + prev +
                        " on " + key);
            }
            log.mod(mod.manifest.name + " cheats id " + std::to_string(id) +
                    " effect_spec: " + describeCheatEffect(cheat.effectSpec) +
                    " -> " + describeCheatEffect(spec));
            cheat.effectSpec = spec;
        }
        if (isNew) {
            log.mod(mod.manifest.name + " added cheat id " + std::to_string(id) +
                    " (keys K-sequence from cheats.json; engine effect: " +
                    describeCheatEffect(cheat.effectSpec) + ")");
        }
    }
}

}  // namespace

void ModLoader::scan(const std::string& modsDir, Logger& log) {
    mods_.clear();
    disabled_.clear();
    std::error_code ec;
    if (!fs::is_directory(modsDir, ec)) {
        log.info("no mods directory (" + modsDir + ") — skipping mod scan");
        return;
    }
    std::vector<fs::path> dirs;
    for (const auto& entry : fs::directory_iterator(modsDir, ec)) {
        if (entry.is_directory()) dirs.push_back(entry.path());
    }
    std::sort(dirs.begin(), dirs.end());
    for (const auto& dir : dirs) {
        std::string dirName = dir.filename().string();
        Mod mod;
        mod.dirName = dirName;
        mod.path = dir.string();
        JsonValue manifest;
        std::string err;
        if (!parseModJson((dir / "mod.json").string(), manifest, err)) {
            mod.disabledReason = dirName + ": no readable mod.json (" + err + ")";
            disabled_.push_back(mod.disabledReason);
            log.mod("disabled mod " + mod.disabledReason);
            continue;
        }
        const JsonValue* name = jsonFind(manifest, "name");
        if (!name || !name->isString() || name->str.empty()) {
            mod.disabledReason = dirName + ": mod.json has no 'name' — disabled";
            disabled_.push_back(mod.disabledReason);
            log.mod("disabled mod " + mod.disabledReason);
            continue;
        }
        mod.manifest.name = name->str;
        const JsonValue* version = jsonFind(manifest, "version");
        if (version && version->isString()) mod.manifest.version = version->str;
        const JsonValue* desc = jsonFind(manifest, "description");
        if (desc && desc->isString()) mod.manifest.description = desc->str;
        // Optional override files (absent = no overrides of that kind).
        auto loadOptional = [&](const char* file, JsonValue& out) {
            std::string path = (dir / file).string();
            if (!fs::exists(path)) return;
            std::string e2;
            if (!parseModJson(path, out, e2)) {
                mod.disabledReason =
                    dirName + ": " + file + " is not valid JSON (" + e2 + ")";
            }
        };
        loadOptional("leaders.json", mod.leaders);
        loadOptional("strings.json", mod.strings);
        loadOptional("rules.json", mod.rules);
        loadOptional("map.json", mod.map);
        loadOptional("cheats.json", mod.cheats);
        if (!mod.disabledReason.empty()) {
            disabled_.push_back(mod.disabledReason);
            log.mod("disabled mod " + mod.disabledReason);
            continue;
        }
        mod.enabled = true;
        mods_.push_back(std::move(mod));
        log.mod("found mod '" + mods_.back().manifest.name + "' in " + dirName);
    }
}

int ModLoader::apply(DataPack& pack, Logger& log) {
    OverrideTracker seen;
    int applied = 0;
    for (auto& mod : mods_) {
        if (!mod.enabled) continue;
        log.mod("applying mod '" + mod.manifest.name + "'" +
                (mod.manifest.version.empty() ? "" : " v" + mod.manifest.version));
        applyLeaders(mod, pack, log, seen);
        applyStrings(mod, pack, log, seen);
        applyRules(mod, pack, log, seen);
        applyMap(mod, pack, log, seen);
        applyCheats(mod, pack, log, seen);
        ++applied;
    }
    return applied;
}

}  // namespace aow
