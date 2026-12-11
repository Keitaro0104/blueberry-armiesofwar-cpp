// main_headless.cpp — Headless smoke test / screenshot tool.
//
// Loads the data pack, applies mods, runs the self-tests (save/load
// round-trip, rules spot checks, fixed-point math, cheat detector, Glu
// archive cross-check when --verify-glu is given), renders the map
// schematic to a PNG, and prints the log. Exit code 0 = pack valid and
// all self-tests passed.
//
// Usage:
//   aow_headless [--datapack DIR] [--mods DIR] [--out FILE]
//                [--width N] [--height N] [--verify-glu DIR] [--log FILE]
// Defaults (when run from cpp/build): --datapack ../../data --mods ../mods
// --out ../out/map.png --width 1280 --height 720 --verify-glu ../../extracted
// --log ../out/run.log
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "app_init.h"
#include "engine_tests.h"
#include "game_data.h"
#include "gen/ai_tables.h"
#include "gen/cheat_detector.h"
#include "gen/fixed_math.h"
#include "gen/glu_archive.h"
#include "gen/rules.h"
#include "gen/save_state.h"
#include "gen/win_objectives.h"
#include "input.h"
#include "mod_loader.h"
#include "render/canvas.h"
#include "render/map_view.h"

namespace fs = std::filesystem;
using namespace aow;

namespace {

struct Options {
    std::string datapack = "../../data";
    std::string mods = "../mods";
    std::string out = "../out/map.png";
    std::string logFile = "../out/run.log";
    std::string verifyGlu = "../../extracted";
    int width = 1280;
    int height = 720;
    bool verifyGluEnabled = true;
};

bool parseArgs(int argc, char** argv, Options& o, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* flag) -> std::string {
            if (i + 1 >= argc) {
                error = std::string("missing value for ") + flag;
                return "";
            }
            return argv[++i];
        };
        if (a == "--datapack") o.datapack = next("--datapack");
        else if (a == "--mods") o.mods = next("--mods");
        else if (a == "--out") o.out = next("--out");
        else if (a == "--log") o.logFile = next("--log");
        else if (a == "--verify-glu") o.verifyGlu = next("--verify-glu");
        else if (a == "--no-verify-glu") o.verifyGluEnabled = false;
        else if (a == "--width") o.width = std::stoi(next("--width"));
        else if (a == "--height") o.height = std::stoi(next("--height"));
        else if (a == "--help") {
            std::cout << "Usage: aow_headless [--datapack DIR] [--mods DIR] [--out FILE]\n"
                         "  [--width N] [--height N] [--verify-glu DIR] [--no-verify-glu]\n"
                         "  [--log FILE]\n";
            std::exit(0);
        } else {
            error = "unknown argument: " + a;
            return false;
        }
        if (!error.empty()) return false;
    }
    return true;
}

struct TestResult {
    int passed = 0, failed = 0;
    void check(bool ok, const std::string& name, Logger& log) {
        if (ok) {
            ++passed;
            log.info("[TEST PASS] " + name);
        } else {
            ++failed;
            log.error("[TEST FAIL] " + name);
        }
    }
};

// --- Save/load round-trip (l.java) ----------------------------------------
// NOTE: continentCounts is DERIVED (not serialized); the test verifies it
// is rebuilt by recomputeCounts() from the loaded territory owners.
void testSaveRoundTrip(const DataPack& pack, Logger& log, TestResult& t) {
    gen::GameState s;
    s.reset();
    s.playerCount = 3;
    s.difficulty = 1;
    s.humanPlayers = 2;
    for (int p = 0; p < 3; ++p) {
        s.objective[static_cast<size_t>(p)] = p;  // 0, 1, 2
        s.armySlotPerPlayer[static_cast<size_t>(p)] = p;
        s.leaderId[static_cast<size_t>(p)] = 100 + p;
        s.cardHands[static_cast<size_t>(p)] = {1, 2, 3, -1, -1};
        s.aiFlagI[static_cast<size_t>(p)] = (p < 2);
        s.aiFlagJ[static_cast<size_t>(p)] = (p >= 2);
    }
    for (size_t i = 0; i < s.territories.size(); ++i) {
        s.territories[i].owner = static_cast<int>(i % 3);
        s.territories[i].units = 3;
    }
    std::vector<int> cont;
    for (const auto& terr : pack.map.territories) cont.push_back(terr.continent);
    s.recomputeCounts(cont);
    s.deckPointer = 2;
    s.engineFlags[0] = true;
    s.extraRows.clear();  // round-trip is only valid with 0 extra rows
    std::string err;
    std::vector<uint8_t> bytes;
    bool okSave = s.save(bytes, err);
    t.check(okSave, "save: GameState serializes (" + err + ")", log);
    if (!okSave) return;
    gen::GameState s2;
    bool okLoad = s2.load(bytes, err);
    t.check(okLoad, "load: GameState deserializes (" + err + ")", log);
    if (!okLoad) return;
    bool same = s2.playerCount == 3 && s2.difficulty == 1 && s2.humanPlayers == 2 &&
                s2.territories.size() == 42 && s2.objective[1] == 1 &&
                s2.armySlotPerPlayer[2] == 2 && s2.leaderId[0] == 100 &&
                s2.cardHands[1][2] == 3 && s2.deckPointer == 2 &&
                s2.engineFlags[0] && s2.territories[5].owner == 2 &&
                s2.territories[5].units == 3;
    t.check(same, "save/load: fields round-trip unchanged", log);
    // Derived counts are rebuilt, not stored: recompute and compare.
    s2.recomputeCounts(cont);
    t.check(s2.continentCounts == s.continentCounts,
            "save/load: continentCounts rebuilt by recomputeCounts()", log);
    // Re-save must be byte-identical (deterministic serializer).
    std::vector<uint8_t> bytes2;
    std::string err2;
    bool okSave2 = s2.save(bytes2, err2);
    t.check(okSave2 && bytes2 == bytes, "save/load: re-save is byte-identical", log);
}

// --- Rules spot checks (e.java, r.java) ------------------------------------
void testRules(const DataPack& pack, Logger& log, TestResult& t) {
    // Trade-in values: 4, 6, 8, 10, 12, 15, 25, 30, 35 (e.c/d).
    int expect[9] = {4, 6, 8, 10, 12, 15, 25, 30, 35};
    bool ok = true;
    for (int i = 0; i < 9; ++i) {
        if (gen::tradeInValueNext(i) != expect[i]) ok = false;
    }
    t.check(ok, "rules: trade-in sequence 4,6,8,10,12,15,25,30,35", log);
    t.check(gen::tradeInValuePrev(6) == 15, "rules: trade-in prev(6) == 15", log);
    // Card sets: same, different, wildcard.
    t.check(gen::isValidCardSet(0, 0, 0), "rules: card set (0,0,0) valid", log);
    t.check(gen::isValidCardSet(0, 1, 2), "rules: card set (0,1,2) valid", log);
    t.check(!gen::isValidCardSet(0, 0, 1), "rules: card set (0,0,1) invalid", log);
    t.check(gen::isValidCardSet(3, 0, 1), "rules: card set (3,0,1) valid (wildcard)", log);
    t.check(gen::isValidCardSet(3, 3, 3), "rules: card set (3,3,3) valid", log);
    // Reinforcement: base max(owned/2, 3) + continent bonus.
    gen::GameState s;
    s.reset();
    s.continentCounts[0] = {4, 0, 0, 0, 0, 0};  // owns all of SA (4)
    s.continentCounts[1] = {0, 0, 0, 0, 0, 0};
    s.continentCounts[2] = {0, 0, 0, 0, 0, 0};
    t.check(gen::baseReinforcement(s, 0) == 3, "rules: base reinforcement max(4/2,3)==3", log);
    t.check(gen::continentBonus(0) == 2 && gen::continentBonus(1) == 5 &&
                gen::continentBonus(5) == 7,
            "rules: continent bonuses 2/5/3/5/2/7", log);
    std::vector<int> cont(42, 0);
    t.check(gen::continentBonusTotal(s, 0, cont) == 2,
            "rules: continent bonus total for full SA == 2", log);
    // Adjacency: 42 territories, 79 edges, symmetric (loader already
    // checked symmetry; re-check the count here).
    int edges = 0;
    for (const auto& row : pack.map.adjacency) edges += static_cast<int>(row.size());
    t.check(edges == 158 && pack.map.territories.size() == 42,
            "rules: adjacency 42 territories, 79 undirected edges", log);
    // Win objectives: objective 13 needs 18 territories with >= 2 units.
    std::vector<gen::TerritoryRules> ts(42);
    for (int i = 0; i < 42; ++i) {
        ts[static_cast<size_t>(i)].owner = 0;
        ts[static_cast<size_t>(i)].units = 2;
    }
    gen::GameState s3;
    s3.reset();
    s3.objective[0] = 13;
    for (int p = 0; p < 3; ++p) s3.continentCounts[static_cast<size_t>(p)].fill(0);
    s3.continentCounts[0] = {4, 9, 6, 7, 4, 12};
    t.check(gen::objectiveComplete(s3, 0, ts),
            "rules: objective 13 complete at 42x2 units", log);
    ts[0].units = 1;
    ts[1].units = 1;
    ts[2].units = 1;
    ts[3].units = 1;
    ts[4].units = 1;  // 37 territories with >= 2 units now
    t.check(gen::objectiveComplete(s3, 0, ts),
            "rules: objective 13 still complete at 37x2 units", log);
    for (int i = 0; i < 25; ++i) ts[static_cast<size_t>(i)].units = 1;
    t.check(!gen::objectiveComplete(s3, 0, ts),
            "rules: objective 13 incomplete at 17x2 units", log);
    // AI tables: auto-resolve win % per difficulty.
    t.check(gen::kAutoResolveWinPct[0] == 37 && gen::kAutoResolveWinPct[1] == 42 &&
                gen::kAutoResolveWinPct[2] == 48,
            "rules: AI auto-resolve pct 37/42/48", log);
}

// --- Fixed-point math (g.java) ----------------------------------------------
void testFixedMath(Logger& log, TestResult& t) {
    const int* table = gen::sineTable();
    t.check(table[0] == 0, "fixed: sine table[0] == 0", log);
    t.check(table[64] == 64, "fixed: sine table[64] == 64 (sin 90deg = 1.0)", log);
    t.check(gen::fixedSin(0) == 0 && gen::fixedSin(64) == 64 &&
                gen::fixedSin(128) == 0 && gen::fixedSin(192) == -64,
            "fixed: sin(0/64/128/192) == 0/64/0/-64", log);
    t.check(gen::fixedCos(0) == 64 && gen::fixedCos(64) == 0 &&
                gen::fixedCos(128) == -64 && gen::fixedCos(192) == 0,
            "fixed: cos(0/64/128/192) == 64/0/-64/0", log);
    t.check(gen::fixedSin(32) > 40 && gen::fixedSin(32) < 50,
            "fixed: sin(45deg) ~= 45 (got " + std::to_string(gen::fixedSin(32)) + ")", log);
    t.check(gen::toFixed(3) == 192 && gen::fixedRound(192) == 3,
            "fixed: toFixed(3)==192, fixedRound(192)==3", log);
}

// --- Cheat detector (q.java) -------------------------------------------------
void testCheats(Logger& log, TestResult& t) {
    gen::CheatDetector d;
    t.check(d.poll(131072) == gen::CheatEffect::None, "cheat: code0 step1 no effect", log);
    t.check(d.poll(16384) == gen::CheatEffect::None, "cheat: code0 step2 no effect", log);
    t.check(d.poll(2048) == gen::CheatEffect::ToggleFlagQ,
            "cheat: code0 (131072,16384,2048) fires ToggleFlagQ", log);
    // Wrong key mid-sequence resets the matcher.
    gen::CheatDetector d2;
    d2.poll(131072);
    t.check(d2.poll(999) == gen::CheatEffect::None, "cheat: wrong key resets matcher", log);
    t.check(d2.poll(131072) == gen::CheatEffect::None,
            "cheat: sequence restarts after reset", log);
    d2.poll(16384);
    t.check(d2.poll(2048) == gen::CheatEffect::ToggleFlagQ,
            "cheat: code0 fires after restart", log);
    // Code 1: deal 5 cards (one-shot).
    gen::CheatDetector d3;
    d3.poll(524288);
    d3.poll(262144);
    t.check(d3.poll(131072) == gen::CheatEffect::DealFiveCards,
            "cheat: code1 fires DealFiveCards", log);
    // Code 2: rigged dice toggles on then off.
    gen::CheatDetector d4;
    d4.poll(16384);
    d4.poll(16384);
    t.check(d4.poll(16384) == gen::CheatEffect::RiggedDiceOn,
            "cheat: code2 first entry -> RiggedDiceOn", log);
    d4.poll(16384);
    d4.poll(16384);
    t.check(d4.poll(16384) == gen::CheatEffect::RiggedDiceOff,
            "cheat: code2 second entry -> RiggedDiceOff", log);
}

// --- Cheat input via abstract events (input.h, user decision 9 Des) --------
// The detector is fed ONLY by InputEvents — no keyboard anywhere. These
// tests drive the whole chain synthetically: toggle button -> keypad
// keys -> detector, plus the pointer router (no window needed).
void testCheatInputEvents(const DataPack& pack, Logger& log, TestResult& t) {
    // Keypad buttons are derived from the loaded cheats.json (not
    // hardcoded): base pack = 5 distinct masks, K1..K5.
    std::vector<CheatKeyDef> keys = cheatKeysFromPack(pack);
    t.check(keys.size() == 5, "cheat input: keypad has 5 buttons (from cheats.json)", log);
    bool masksOk = keys.size() == 5 && keys[0].mask == 131072 && keys[1].mask == 16384 &&
                   keys[2].mask == 2048 && keys[3].mask == 524288 && keys[4].mask == 262144;
    t.check(masksOk, "cheat input: keypad masks K1..K5 == 131072/16384/2048/524288/262144",
            log);
    bool labelsOk = keys.size() == 5 && keys[0].label == "K1" && keys[4].label == "K5";
    t.check(labelsOk, "cheat input: keypad labels K1..K5", log);

    CheatInput cheat(pack.cheats);
    auto keyEvent = [](int mask) {
        return InputEvent{InputEventKind::CheatKey, 0, 0, mask};
    };
    auto toggleEvent = []() {
        return InputEvent{InputEventKind::CheatModeToggle, 0, 0, 0};
    };
    t.check(!cheat.cheatMode(), "cheat input: mode starts OFF", log);
    // Keys are ignored while the mode is OFF.
    t.check(cheat.onEvent(keyEvent(131072), log) == gen::CheatEffect::None,
            "cheat input: key ignored while mode OFF", log);
    t.check(cheat.onEvent(keyEvent(16384), log) == gen::CheatEffect::None,
            "cheat input: 2nd key ignored while mode OFF", log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::None,
            "cheat input: no effect fired while mode OFF", log);
    // Toggle ON, then code 0 via K1 K2 K3 events.
    cheat.onEvent(toggleEvent(), log);
    t.check(cheat.cheatMode(), "cheat input: toggle event turns mode ON", log);
    t.check(cheat.onEvent(keyEvent(131072), log) == gen::CheatEffect::None,
            "cheat input: code0 step1 (K1) no effect", log);
    t.check(cheat.onEvent(keyEvent(16384), log) == gen::CheatEffect::None,
            "cheat input: code0 step2 (K2) no effect", log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::ToggleFlagQ,
            "cheat input: code0 (K1 K2 K3) fires ToggleFlagQ", log);
    // Wrong key resets the matcher (event path, same as q.c()).
    cheat.onEvent(keyEvent(131072), log);
    t.check(cheat.onEvent(keyEvent(999), log) == gen::CheatEffect::None,
            "cheat input: wrong key resets matcher", log);
    cheat.onEvent(keyEvent(131072), log);
    cheat.onEvent(keyEvent(16384), log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::ToggleFlagQ,
            "cheat input: code0 fires again after reset", log);
    // Code 1 via K4 K5 K1, code 2 via K2 K2 K2 (on then off).
    cheat.onEvent(keyEvent(524288), log);
    cheat.onEvent(keyEvent(262144), log);
    t.check(cheat.onEvent(keyEvent(131072), log) == gen::CheatEffect::DealFiveCards,
            "cheat input: code1 (K4 K5 K1) fires DealFiveCards", log);
    cheat.onEvent(keyEvent(16384), log);
    cheat.onEvent(keyEvent(16384), log);
    t.check(cheat.onEvent(keyEvent(16384), log) == gen::CheatEffect::RiggedDiceOn,
            "cheat input: code2 (K2 K2 K2) -> RiggedDiceOn", log);
    t.check(cheat.riggedDice(), "cheat input: riggedDice flag set", log);
    cheat.onEvent(keyEvent(16384), log);
    cheat.onEvent(keyEvent(16384), log);
    t.check(cheat.onEvent(keyEvent(16384), log) == gen::CheatEffect::RiggedDiceOff,
            "cheat input: code2 again -> RiggedDiceOff", log);
    t.check(!cheat.riggedDice(), "cheat input: riggedDice flag cleared", log);
    // Leaving cheat mode abandons a half-entered sequence.
    cheat.onEvent(keyEvent(131072), log);
    cheat.onEvent(toggleEvent(), log);
    t.check(!cheat.cheatMode(), "cheat input: toggle event turns mode OFF", log);
    cheat.onEvent(toggleEvent(), log);
    t.check(cheat.onEvent(keyEvent(16384), log) == gen::CheatEffect::None,
            "cheat input: half-entered sequence abandoned on mode OFF", log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::None,
            "cheat input: abandoned sequence does not complete", log);
    // Pointer events never touch the detector.
    InputEvent ptr{InputEventKind::PointerDown, 100, 100, 0};
    t.check(cheat.onEvent(ptr, log) == gen::CheatEffect::None,
            "cheat input: pointer events ignored by cheat handler", log);
}

// --- Mod loader: cheats.json overrides (REWRITE-DESIGN.md §4) -------------
// The example mod mods/contoh-cheat-baru/ (applied at startup by initApp)
// adds cheat id 3 (K3 K3 K3); a synthetic temp-dir mod below exercises the
// skip rules on a copy of the pack so the real pack stays untouched.
void testModCheats(const DataPack& pack, Logger& log, TestResult& t) {
    // 1. Example mod: cheat id 3 added, keypad unchanged (reuses K3).
    t.check(pack.cheats.size() == 4, "mod cheats: example mod adds cheat id 3", log);
    bool id3 = false;
    for (const auto& c : pack.cheats) {
        if (c.id == 3 && c.keys.size() == 3 && c.keys[0] == 2048 && c.keys[1] == 2048 &&
            c.keys[2] == 2048)
            id3 = true;
    }
    t.check(id3, "mod cheats: cheat id 3 keys are K3 K3 K3", log);
    auto keys = cheatKeysFromPack(pack);
    t.check(keys.size() == 5, "mod cheats: keypad still 5 buttons (no new mask)", log);
    // Firing id 3 is logged but has no engine effect yet (Fase 2b).
    CheatInput cheat(pack.cheats);
    auto keyEvent = [](int mask) {
        return InputEvent{InputEventKind::CheatKey, 0, 0, mask};
    };
    cheat.onEvent(InputEvent{InputEventKind::CheatModeToggle, 0, 0, 0}, log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::None,
            "mod cheats: code3 step1 no effect", log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::None,
            "mod cheats: code3 step2 no effect", log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::None,
            "mod cheats: code3 (K3 K3 K3) fires with no engine effect yet", log);
    t.check(!cheat.riggedDice(), "mod cheats: code3 does not touch riggedDice", log);
    // Base codes still fire after the mod-added code (regression).
    cheat.onEvent(keyEvent(131072), log);
    cheat.onEvent(keyEvent(16384), log);
    t.check(cheat.onEvent(keyEvent(2048), log) == gen::CheatEffect::ToggleFlagQ,
            "mod cheats: code0 still fires after mod-added code", log);

    // 2. Skip rules + override of an existing cheat, on a copy of the pack.
    fs::path tmpMods = fs::temp_directory_path() / "aow-test-mods-cheats";
    std::error_code ec;
    fs::remove_all(tmpMods, ec);
    fs::create_directories(tmpMods / "mod-uji-cheat", ec);
    {
        std::ofstream mf(tmpMods / "mod-uji-cheat" / "mod.json");
        mf << R"({"name": "Mod Uji Cheat", "version": "0.0.1"})";
    }
    {
        std::ofstream cf(tmpMods / "mod-uji-cheat" / "cheats.json");
        cf << R"({"cheats": [
            {"id": 1, "effect": "efek uji mod", "effect_status": "MOD"},
            {"id": 4, "keys": [131072, 131072, 131072], "effect": "kode uji baru", "effect_status": "MOD"},
            {"id": 2, "keys": [16384, 16384]},
            {"id": 9, "keys": [2048, 2048, 2048]},
            {"keys": [2048, 2048, 2048]}
        ]})";
    }
    DataPack copy = pack;
    ModLoader loader;
    loader.scan(tmpMods.string(), log);
    int applied = loader.apply(copy, log);
    t.check(applied == 1 && loader.disabled().empty(),
            "mod cheats: synthetic mod scans and applies", log);
    t.check(copy.cheats.size() == 5,
            "mod cheats: only the valid new id appends (size 4 -> 5)", log);
    bool overrideOk = copy.cheats.size() > 1 && copy.cheats[1].effect == "efek uji mod" &&
                      copy.cheats[1].keys.size() == 3 && copy.cheats[1].keys[0] == 524288 &&
                      copy.cheats[1].keys[1] == 262144 && copy.cheats[1].keys[2] == 131072;
    t.check(overrideOk, "mod cheats: existing id override changes text, keeps keys", log);
    bool badKeysSkipped = copy.cheats.size() > 2 && copy.cheats[2].keys.size() == 3 &&
                          copy.cheats[2].keys[0] == 16384 && copy.cheats[2].keys[1] == 16384 &&
                          copy.cheats[2].keys[2] == 16384;
    t.check(badKeysSkipped, "mod cheats: entry with 2 keys is skipped", log);
    bool newOk = copy.cheats.size() == 5 && copy.cheats[4].id == 4 &&
                 copy.cheats[4].keys.size() == 3 && copy.cheats[4].keys[0] == 131072 &&
                 copy.cheats[4].effect == "kode uji baru";
    t.check(newOk, "mod cheats: new id 4 appended with its keys", log);
    fs::remove_all(tmpMods, ec);
}

// --- Pointer routing (routePointerDown, no window needed) -------------------
void testPointerRouting(const DataPack& pack, Logger& log, TestResult& t) {
    MapView view(pack, 1280, 720, log);
    view.setCheatKeys(cheatKeysFromPack(pack));
    // Touch targets (user decision 9 Des: full touch): toggle + every
    // keypad button must be >= 44 px tall for fingers.
    t.check(view.cheatToggleRect().h >= 44,
            "touch: CHEAT toggle height >= 44 px", log);
    bool keysTall = true;
    for (int i = 0; i < 5; ++i) keysTall = keysTall && view.cheatKeyRect(i).h >= 44;
    t.check(keysTall, "touch: all 5 keypad buttons >= 44 px tall", log);
    CheatInput cheat(pack.cheats);
    auto toggleCenter = [&]() {
        auto r = view.cheatToggleRect();
        return std::make_pair(r.x + r.w / 2, r.y + r.h / 2);
    };
    // Tap the toggle -> CheatModeToggle event.
    auto tc = toggleCenter();
    InputEvent ev = routePointerDown(view, tc.first, tc.second);
    t.check(ev.kind == InputEventKind::CheatModeToggle,
            "routing: tap on CHEAT button -> CheatModeToggle", log);
    cheat.onEvent(ev, log);
    view.setCheatMode(cheat.cheatMode());
    t.check(view.cheatMode(), "routing: view mode synced ON after toggle", log);
    // Tap keypad button K1 -> CheatKey with mask 131072.
    auto k0 = view.cheatKeyRect(0);
    ev = routePointerDown(view, k0.x + k0.w / 2, k0.y + k0.h / 2);
    t.check(ev.kind == InputEventKind::CheatKey && ev.mask == 131072,
            "routing: tap on K1 -> CheatKey mask 131072", log);
    // Tap keypad button K5 -> CheatKey with mask 262144.
    auto k4 = view.cheatKeyRect(4);
    ev = routePointerDown(view, k4.x + k4.w / 2, k4.y + k4.h / 2);
    t.check(ev.kind == InputEventKind::CheatKey && ev.mask == 262144,
            "routing: tap on K5 -> CheatKey mask 262144", log);
    // Tap the middle of the map -> PointerDown (map interaction).
    ev = routePointerDown(view, 640, 300);
    t.check(ev.kind == InputEventKind::PointerDown,
            "routing: tap on map -> PointerDown", log);
    // Toggle OFF, then the same keypad tap routes to the map instead.
    tc = toggleCenter();
    ev = routePointerDown(view, tc.first, tc.second);
    cheat.onEvent(ev, log);
    view.setCheatMode(cheat.cheatMode());
    t.check(!view.cheatMode(), "routing: view mode synced OFF after 2nd toggle", log);
    ev = routePointerDown(view, k0.x + k0.w / 2, k0.y + k0.h / 2);
    t.check(ev.kind == InputEventKind::PointerDown,
            "routing: keypad tap while mode OFF -> PointerDown (not CheatKey)", log);
}

// --- Glu archive cross-check (h.X/h.Y vs data pack) -------------------------
void testVerifyGlu(const DataPack& pack, const std::string& extractedDir, Logger& log,
                   TestResult& t) {
    if (!fs::is_directory(extractedDir)) {
        log.warn("--verify-glu: directory not found: " + extractedDir + " — skipped");
        return;
    }
    int files = 0, okFiles = 0;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(extractedDir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".glu") continue;
        ++files;
        std::string err;
        GluArchive arc;
        if (arc.load(entry.path().string(), err)) {
            ++okFiles;
        } else {
            log.error("--verify-glu: " + entry.path().filename().string() + ": " + err);
        }
    }
    t.check(files > 0, "--verify-glu: found .glu files in " + extractedDir, log);
    t.check(okFiles == files,
            "--verify-glu: all " + std::to_string(files) + " .glu TOCs parse", log);

    // Cross-check the raw streams (119/185/187.glu) vs data/map.json.
    // These .glu files are RAW streams, not aggregates: GluArchive::load
    // keeps their bytes in rawBytes() and readWidgetStream etc. parse them.
    auto loadRaw = [&](const std::string& file, std::vector<uint8_t>& bytes) -> bool {
        std::string err;
        GluArchive arc;
        if (!arc.load(extractedDir + "/" + file, err)) {
            log.warn("--verify-glu: cannot load " + file + " (" + err + ")");
            return false;
        }
        bytes = arc.rawBytes();
        return true;
    };
    {
        std::vector<uint8_t> bytes;
        if (loadRaw("119.glu", bytes)) {
            std::vector<WidgetRecord> widgets;
            std::string err;
            bool ok = readWidgetStream(bytes, widgets, err);
            t.check(ok, "--verify-glu: 119.glu widget stream parses (" + err + ")", log);
            if (ok) {
                t.check(widgets.size() == pack.map.territories.size(),
                        "--verify-glu: 119.glu widget count == map.json territory count",
                        log);
                int mismatches = 0;
                for (size_t i = 0; i < widgets.size() &&
                                  i < pack.map.territories.size();
                     ++i) {
                    const auto& w = widgets[i];
                    const auto& terr = pack.map.territories[i];
                    // Neighbors are compared as SETS: the converter sorts
                    // them (map.json [2,6,9]) while the stream keeps the
                    // original order ([6,9,2]). Adjacency is unordered.
                    std::vector<int> a = w.neighbors, b = terr.neighbors;
                    std::sort(a.begin(), a.end());
                    std::sort(b.begin(), b.end());
                    if (w.index != terr.id || w.continent != terr.continent ||
                        w.z != terr.z || w.x != terr.posX || w.y != terr.posY ||
                        a != b) {
                        ++mismatches;
                    }
                }
                t.check(mismatches == 0,
                        "--verify-glu: 119.glu widgets match map.json (mismatches=" +
                            std::to_string(mismatches) + ")",
                        log);
            }
        }
    }
    {
        std::vector<uint8_t> bytes;
        if (loadRaw("185.glu", bytes)) {
            std::vector<std::pair<int, int>> badges;
            std::string err;
            bool ok = readBadgeStream(bytes, badges, err);
            t.check(ok, "--verify-glu: 185.glu badge stream parses (" + err + ")", log);
            if (ok) {
                t.check(badges.size() == pack.map.territories.size(),
                        "--verify-glu: 185.glu badge count == 42", log);
                // Badge rows are NOT in territory order: o.g() maps row r
                // to the territory whose name string id is o[r] (o.java
                // static array, 42 resource ids, badge order). The entry
                // id is the low 15 bits of the resource id.
                static const int kBadgeOrderIds[42] = {
                    570360353, 570360291, 570360288, 570360330, 570360408, 570360149,
                    570360228, 570360088, 570360388, 570360175, 570360275, 570360340,
                    570360098, 570360319, 570360189, 570360205, 570360240, 570360282,
                    570360397, 570360373, 570360179, 570360077, 570360303, 570360124,
                    570360161, 570360368, 570360101, 570360369, 570360074, 570360249,
                    570360243, 570360331, 570360231, 570360168, 570360441, 570360165,
                    570360460, 570360148, 570360223, 570360428, 570360352, 570360299,
                };
                std::map<int, const Territory*> byStringEntry;
                for (const auto& terr : pack.map.territories) {
                    byStringEntry[terr.stringEntry] = &terr;
                }
                int mismatches = 0;
                for (size_t r = 0; r < badges.size() && r < 42; ++r) {
                    int entry = kBadgeOrderIds[r] & 0x7FFF;
                    auto it = byStringEntry.find(entry);
                    if (it == byStringEntry.end()) {
                        ++mismatches;
                        continue;
                    }
                    if (badges[r].first != it->second->badgeX ||
                        badges[r].second != it->second->badgeY) {
                        ++mismatches;
                    }
                }
                t.check(mismatches == 0,
                        "--verify-glu: 185.glu badges match map.json via o[] order "
                        "(mismatches=" +
                            std::to_string(mismatches) + ")",
                        log);
            }
        }
    }
    {
        std::vector<uint8_t> bytes;
        if (loadRaw("187.glu", bytes)) {
            MapHeader header;
            std::vector<std::pair<int, int>> markers;
            std::string err;
            bool ok = readMarkerStream(bytes, header, markers, err);
            t.check(ok, "--verify-glu: 187.glu marker stream parses (" + err + ")", log);
            if (ok) {
                t.check(header.width == 2608 && header.height == 1121 &&
                            header.i == 241 && header.j == 160 && header.k == 160,
                        "--verify-glu: 187.glu header 2608x1121 scroll(241,160,160)", log);
                // readMarkerStream returns every pair in the file (57).
                // The ORIGINAL reader o.c() caps at e.length (56), so the
                // 57th pair is never read by the game — the cap lives in
                // o.c(), not in the stream. The converter kept all 57.
                t.check(markers.size() == 57,
                        "--verify-glu: 187.glu stream holds 57 marker pairs "
                        "(game reads only 56 — o.c() cap quirk)",
                        log);
                int mismatches = 0;
                for (size_t i = 0; i < markers.size() &&
                                  i < pack.map.markers.size();
                     ++i) {
                    if (markers[i].first != pack.map.markers[i].x ||
                        markers[i].second != pack.map.markers[i].y) {
                        ++mismatches;
                    }
                }
                t.check(mismatches == 0,
                        "--verify-glu: 187.glu markers match map.json (mismatches=" +
                            std::to_string(mismatches) + ")",
                        log);
                t.check(pack.map.markers.size() == 57,
                        "--verify-glu: map.json keeps all 57 marker pairs", log);
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    Options opts;
    std::string argErr;
    if (!parseArgs(argc, argv, opts, argErr)) {
        std::cerr << "error: " << argErr << "\n";
        return 2;
    }
    Logger log;
    log.info("aow_headless — Armies of War Fase 2 foundation smoke test");

    // 1. Load + validate the data pack, scan + apply mods.
    AppInit app;
    if (!initApp(opts.datapack, opts.mods, app, log)) {
        log.print();
        return 1;
    }
    DataPack& pack = app.pack;
    int applied = app.modsApplied;

    // 2. Self-tests.
    TestResult tests;
    testSaveRoundTrip(pack, log, tests);
    testRules(pack, log, tests);
    testFixedMath(log, tests);
    testCheats(log, tests);
    testCheatInputEvents(pack, log, tests);
    testModCheats(pack, log, tests);
    testPointerRouting(pack, log, tests);
    testEngine(pack, log, [&](bool ok, const std::string& name) {
        tests.check(ok, name, log);
    });
    if (opts.verifyGluEnabled) testVerifyGlu(pack, opts.verifyGlu, log, tests);
    log.info("self-tests: " + std::to_string(tests.passed) + " passed, " +
             std::to_string(tests.failed) + " failed");

    // 3. Render the map schematic to a PNG.
    fs::create_directories(fs::path(opts.out).parent_path());
    Canvas canvas(opts.width, opts.height);
    MapView view(pack, opts.width, opts.height, log);
    view.setCheatKeys(cheatKeysFromPack(pack));
    // Select a territory for the screenshot so the info panel is populated.
    view.select(0);  // Greenland
    view.render(canvas);
    std::string pngErr;
    if (!canvas.savePng(opts.out, pngErr)) {
        log.error("cannot write " + opts.out + ": " + pngErr);
        log.print();
        return 1;
    }
    log.info("map screenshot written: " + opts.out + " (" +
             std::to_string(opts.width) + "x" + std::to_string(opts.height) + ")");

    // 4. Second screenshot with cheat mode ON (toggle + keypad visible).
    // Same view, same demo state — only the cheat UI differs.
    fs::path cheatOut = fs::path(opts.out).parent_path() / "map_cheat.png";
    Canvas cheatCanvas(opts.width, opts.height);
    view.setCheatMode(true);
    view.render(cheatCanvas);
    if (!cheatCanvas.savePng(cheatOut.string(), pngErr)) {
        log.error("cannot write " + cheatOut.string() + ": " + pngErr);
        log.print();
        return 1;
    }
    log.info("cheat screenshot written: " + cheatOut.string() + " (cheat mode ON)");

    // 5. Write the log file.
    if (!opts.logFile.empty()) {
        fs::create_directories(fs::path(opts.logFile).parent_path());
        std::ofstream out(opts.logFile);
        for (const auto& line : log.lines) out << line << "\n";
    }
    log.print();
    if (tests.failed > 0) {
        std::cerr << "FAIL: " << tests.failed << " self-test(s) failed\n";
        return 1;
    }
    std::cout << "OK: pack valid, " << tests.passed << " self-tests passed, "
              << applied << " mod(s) applied\n";
    return 0;
}
