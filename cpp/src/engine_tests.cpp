// Fase 2b engine tests + full-game headless simulation.
//
// Every rule asserted here is traced to the decompile (see the citations
// in game_engine.h/.cpp). The simulation is a TEST POLICY, not original
// behaviour: the human trades whenever a set exists, dumps reinforcement
// onto the weakest owned border territory, attacks weaker neighbours
// (max 20 attacks/turn), and makes one move per turn. It proves the
// engine runs a whole game end-to-end, not that the policy plays well.

#include "engine_tests.h"

#include <algorithm>
#include <climits>
#include <memory>

#include "gen/game_engine.h"
#include "gen/rules.h"
#include "input.h"
#include "shell_game.h"

namespace aow {

using gen::GameEngine;
using gen::Phase;

namespace {

// --- small helpers ---------------------------------------------------------

int totalUnits(const GameEngine& eng) {
    int sum = 0;
    for (const auto& t : eng.state().territories) sum += t.units;
    return sum;
}

bool hasEnemyNeighbour(const GameEngine& eng, const DataPack& pack, int player,
                       int territory) {
    for (int n : pack.map.adjacency[static_cast<size_t>(territory)]) {
        if (eng.state().territories[static_cast<size_t>(n)].owner != player)
            return true;
    }
    return false;
}

bool allNeighboursFriendly(const GameEngine& eng, const DataPack& pack,
                           int player, int territory) {
    for (int n : pack.map.adjacency[static_cast<size_t>(territory)]) {
        if (eng.state().territories[static_cast<size_t>(n)].owner != player)
            return false;
    }
    return true;
}

// Invariants that must hold at every observed point of a game:
// all 42 territories owned by a player in the game, no negative units,
// hands within the 5-card limit, deck intact (44 rows).
bool invariantsHold(const GameEngine& eng, std::string& why) {
    const auto& s = eng.state();
    if (s.playerCount < 2 || s.playerCount > 6) {
        why = "bad playerCount";
        return false;
    }
    int owned = 0;
    for (int t = 0; t < 42; ++t) {
        int owner = s.territories[static_cast<size_t>(t)].owner;
        int units = s.territories[static_cast<size_t>(t)].units;
        if (owner < 0 || owner >= s.playerCount) {
            why = "territory " + std::to_string(t) + " has bad owner";
            return false;
        }
        if (units < 0) {
            why = "territory " + std::to_string(t) + " has negative units";
            return false;
        }
        ++owned;
    }
    if (owned != 42) {
        why = "not all territories owned";
        return false;
    }
    for (int p = 0; p < s.playerCount; ++p) {
        if (eng.handSize(p) > 5) {
            why = "player hand over 5 cards";
            return false;
        }
    }
    if (eng.deckRows() != 44) {
        why = "deck is not 44 rows";
        return false;
    }
    return true;
}

bool makeEngine(const DataPack& pack, Logger& log, GameEngine& eng,
                uint64_t seed, int difficulty = 1) {
    std::string err;
    if (!eng.buildAiTables(err)) {
        log.error("engine test: buildAiTables failed: " + err);
        return false;
    }
    gen::GameConfig cfg;
    cfg.players = 3;
    cfg.humans = 1;
    cfg.difficulty = difficulty;
    cfg.seed = seed;
    eng.newGame(cfg);
    return true;
}

// Weakest owned territory (fewest units); borderOnly restricts to
// territories with an enemy neighbour. -1 when none qualifies.
int weakestOwned(const GameEngine& eng, const DataPack& pack, int player,
                 bool borderOnly, int continent = -1) {
    int best = -1;
    int bestUnits = INT_MAX;
    for (int t = 0; t < 42; ++t) {
        if (!eng.owns(player, t)) continue;
        if (continent >= 0 && eng.territoryContinent(t) != continent) continue;
        if (borderOnly && !hasEnemyNeighbour(eng, pack, player, t)) continue;
        int u = eng.state().territories[static_cast<size_t>(t)].units;
        if (u < bestUnits) {
            bestUnits = u;
            best = t;
        }
    }
    return best;
}

// Drive the first round (states 152/160/142-144) to completion: the
// human places 1 unit at a time on the weakest owned territory, AI
// first-round players are auto-advanced by the engine. Ends at
// kExchange for player 0.
bool finishFirstRound(GameEngine& eng, const DataPack& pack, Logger& log) {
    int guard = 0;
    while (eng.phase() == Phase::kDistribute) {
        if (++guard > 500) {
            log.error("first round: guard tripped");
            return false;
        }
        int p = eng.currentPlayer();
        std::string err;
        // Continent bonuses (v[]) must be placed before the base pool.
        bool placed = false;
        for (int c = 0; c < 6; ++c) {
            int left = eng.continentBonusRemaining(c);
            if (left <= 0) continue;
            int t = weakestOwned(eng, pack, p, false, c);
            if (t < 0) {
                log.error("first round: no territory in continent " +
                          std::to_string(c));
                return false;
            }
            if (!eng.distributeContinent(c, t, left, err)) {
                log.error("first round distributeContinent failed: " + err);
                return false;
            }
            placed = true;
            break;
        }
        if (placed) continue;
        int t = weakestOwned(eng, pack, p, false);
        if (t < 0) {
            log.error("first round: current player owns nothing");
            return false;
        }
        if (!eng.distribute(t, 1, err)) {
            log.error("first round distribute failed: " + err);
            return false;
        }
    }
    return eng.phase() == Phase::kExchange && eng.currentPlayer() == 0;
}

// Fresh engine at kBattle for the human: first round done, exchange
// confirmed, all reinforcement dumped onto the weakest owned border
// territory. Returns the chosen (from, to) attack pair.
bool setupBattle(GameEngine& eng, const DataPack& pack, Logger& log,
                 uint64_t seed, int& from, int& to) {
    if (!makeEngine(pack, log, eng, seed)) return false;
    if (!finishFirstRound(eng, pack, log)) return false;
    std::string err;
    if (!eng.confirmExchangeDone(err)) {
        log.error("setupBattle: confirmExchangeDone failed: " + err);
        return false;
    }
    int p = eng.currentPlayer();
    for (int c = 0; c < 6; ++c) {
        int left = eng.continentBonusRemaining(c);
        if (left <= 0) continue;
        int t = weakestOwned(eng, pack, p, true, c);
        if (t < 0) t = weakestOwned(eng, pack, p, false, c);
        if (!eng.distributeContinent(c, t, left, err)) {
            log.error("setupBattle: distributeContinent failed: " + err);
            return false;
        }
    }
    int best = weakestOwned(eng, pack, p, true);
    if (best < 0) best = weakestOwned(eng, pack, p, false);
    if (best < 0) return false;
    if (!eng.distribute(best, eng.reinforcement(), err)) {
        log.error("setupBattle: distribute failed: " + err);
        return false;
    }
    if (eng.phase() != Phase::kBattle) {
        log.error("setupBattle: expected kBattle after distribute");
        return false;
    }
    from = best;
    to = -1;
    int fewest = INT_MAX;
    for (int n : pack.map.adjacency[static_cast<size_t>(best)]) {
        if (eng.owns(p, n)) continue;
        int u = eng.state().territories[static_cast<size_t>(n)].units;
        if (u < fewest) {
            fewest = u;
            to = n;
        }
    }
    if (to < 0) {
        log.error("setupBattle: no enemy neighbour for the attack source");
        return false;
    }
    return true;
}

// Advance a fresh engine to the start of the first AI turn (player 1 at
// kExchange): first round, human exchange + distribute + battle skip +
// move skip + endTurn.
bool advanceToAiTurn(GameEngine& eng, const DataPack& pack, Logger& log,
                     uint64_t seed) {
    if (!makeEngine(pack, log, eng, seed)) return false;
    if (!finishFirstRound(eng, pack, log)) return false;
    std::string err;
    if (!eng.confirmExchangeDone(err)) return false;
    for (int c = 0; c < 6; ++c) {
        int left = eng.continentBonusRemaining(c);
        if (left <= 0) continue;
        int t = weakestOwned(eng, pack, 0, true, c);
        if (t < 0) t = weakestOwned(eng, pack, 0, false, c);
        if (!eng.distributeContinent(c, t, left, err)) return false;
    }
    int dest = weakestOwned(eng, pack, 0, false);
    if (!eng.distribute(dest, eng.reinforcement(), err)) return false;
    if (eng.phase() != Phase::kBattle) return false;
    eng.endBattlePhase();
    if (eng.phase() != Phase::kMove) return false;
    eng.endTurn();
    // NOTE: after a human endTurn the phase is still kMove -- it only
    // becomes kExchange when runAiTurn() calls beginTurn() for the AI.
    return eng.currentPlayer() == 1 && eng.isCurrentPlayerAI();
}

// --- the simulation driver -------------------------------------------------

struct SimFlags {
    bool cheat0JumpDone = false;
    bool cheat1DealDone = false;
    bool riggedDone = false;
    bool reloadDone = false;
};

struct SimResult {
    int winner = -1;
    int turns = 0;
    bool hitCap = false;
    bool crashed = false;
    int eliminations = 0;
    std::string endReason;
};

// One full human turn under the documented test policy.
bool playHumanTurn(GameEngine& eng, const DataPack& pack, Logger& log,
                   SimFlags& flags) {
    std::string err;
    int p = eng.currentPlayer();
    if (eng.phase() != Phase::kExchange) {
        log.error("sim: human turn started outside kExchange");
        return false;
    }
    // Cheat 1 demo (once): deal 5 cards, then trade if a set exists.
    if (!flags.cheat1DealDone) {
        eng.fireCheat(1);
        flags.cheat1DealDone = true;
    }
    auto sets = eng.validSets(p);
    if (!sets.empty()) {
        int value = eng.tradeCards(p, sets[0][0], sets[0][1], sets[0][2], err);
        if (value < 0) {
            log.error("sim: tradeCards failed: " + err);
            return false;
        }
    }
    if (!eng.confirmExchangeDone(err)) {
        log.error("sim: confirmExchangeDone failed: " + err);
        return false;
    }
    // Distribute: continent bonuses first, then the base pool, all onto
    // the weakest owned border territory.
    for (int c = 0; c < 6; ++c) {
        int left = eng.continentBonusRemaining(c);
        if (left <= 0) continue;
        int t = weakestOwned(eng, pack, p, true, c);
        if (t < 0) t = weakestOwned(eng, pack, p, false, c);
        if (!eng.distributeContinent(c, t, left, err)) {
            log.error("sim: distributeContinent failed: " + err);
            return false;
        }
    }
    int dest = weakestOwned(eng, pack, p, true);
    if (dest < 0) dest = weakestOwned(eng, pack, p, false);
    if (eng.reinforcement() > 0) {
        if (!eng.distribute(dest, eng.reinforcement(), err)) {
            log.error("sim: distribute failed: " + err);
            return false;
        }
    }
    if (eng.phase() != Phase::kBattle) {
        log.error("sim: expected kBattle after distribute");
        return false;
    }
    // Battle: up to 20 attacks on weaker enemy neighbours.
    for (int a = 0; a < 20 && !eng.isGameOver(); ++a) {
        int bestFrom = -1;
        int bestTo = -1;
        int bestMargin = 0;
        for (int t = 0; t < 42; ++t) {
            if (!eng.owns(p, t)) continue;
            int att = eng.state().territories[static_cast<size_t>(t)].units;
            if (att <= 1) continue;
            for (int n : pack.map.adjacency[static_cast<size_t>(t)]) {
                if (eng.owns(p, n)) continue;
                int def = eng.state().territories[static_cast<size_t>(n)].units;
                if (att > def && att - def > bestMargin) {
                    bestMargin = att - def;
                    bestFrom = t;
                    bestTo = n;
                }
            }
        }
        if (bestFrom < 0) break;
        if (!eng.selectAttack(bestFrom, bestTo, err)) break;
        // Rigged-dice demo (once): one rigged attack, then switch off.
        bool riggedThisAttack = false;
        if (!flags.riggedDone) {
            eng.fireCheat(2);
            riggedThisAttack = true;
        }
        gen::BattleOutcome out = eng.attack(err);
        if (riggedThisAttack) {
            eng.fireCheat(2);
            flags.riggedDone = true;
        }
        if (!err.empty()) {
            log.error("sim: attack failed: " + err);
            return false;
        }
        if (out.conquered) {
            int w = std::max(1, std::min(out.attackerUnitsLeft - 1, 3));
            if (!eng.occupy(w, err)) {
                log.error("sim: occupy failed: " + err);
                return false;
            }
        }
    }
    if (eng.isGameOver()) return true;
    eng.endBattlePhase();
    if (eng.phase() != Phase::kMove) {
        log.error("sim: expected kMove after endBattlePhase");
        return false;
    }
    // Move: strongest interior territory -> weakest owned neighbour.
    int bestFrom = -1;
    int bestUnits = 0;
    for (int t = 0; t < 42; ++t) {
        if (!eng.owns(p, t)) continue;
        if (!allNeighboursFriendly(eng, pack, p, t)) continue;
        int movable = eng.movableUnits(t);
        if (movable <= 0) continue;
        int u = eng.state().territories[static_cast<size_t>(t)].units;
        if (u > bestUnits) {
            bestUnits = u;
            bestFrom = t;
        }
    }
    if (bestFrom >= 0) {
        int bestTo = -1;
        int fewest = INT_MAX;
        for (int n : pack.map.adjacency[static_cast<size_t>(bestFrom)]) {
            if (!eng.owns(p, n)) continue;
            int u = eng.state().territories[static_cast<size_t>(n)].units;
            if (u < fewest) {
                fewest = u;
                bestTo = n;
            }
        }
        if (bestTo >= 0) {
            int movable = eng.movableUnits(bestFrom);
            if (!eng.moveUnits(bestFrom, bestTo, movable, err)) {
                log.error("sim: moveUnits failed: " + err);
                return false;
            }
        }
    }
    eng.endTurn();
    return true;
}

// Run one full game. When `withReload` is true, the engine is saved and
// reloaded once at the start of round 5 (a turn boundary, phase
// kExchange) and the loaded engine continues the game. NOTE: the RNG
// state is NOT serialized (faithful to l.java -- h.d's Random is a
// static), so a reloaded game diverges from a non-reloaded replay
// after the reload point. Determinism is therefore only asserted
// between runs with the same reload policy.
SimResult runSimGame(const DataPack& pack, Logger& log, uint64_t seed,
                     int maxTurns, bool withReload) {
    SimResult res;
    auto eng = std::make_unique<GameEngine>(pack, &log);
    if (!makeEngine(pack, log, *eng, seed)) {
        res.crashed = true;
        res.endReason = "makeEngine failed";
        return res;
    }
    if (!finishFirstRound(*eng, pack, log)) {
        res.crashed = true;
        res.endReason = "first round failed";
        return res;
    }
    SimFlags flags;
    std::string why;
    if (!invariantsHold(*eng, why)) {
        res.crashed = true;
        res.endReason = "invariants after first round: " + why;
        return res;
    }
    int aliveBefore[3] = {1, 1, 1};
    int guard = 0;
    int guardMax = maxTurns * 6 + 100;
    while (!eng->isGameOver() && eng->turnCount() < maxTurns) {
        if (++guard > guardMax) {
            res.crashed = true;
            res.endReason = "driver guard tripped (turn not advancing)";
            return res;
        }
        // Mid-game save/load demo at the start of round 5.
        if (withReload && !flags.reloadDone && eng->turnCount() >= 5 &&
            !eng->isCurrentPlayerAI() && eng->phase() == Phase::kExchange) {
            std::vector<uint8_t> bytes;
            std::string err;
            if (!eng->save(bytes, err)) {
                res.crashed = true;
                res.endReason = "mid-game save failed: " + err;
                return res;
            }
            auto loaded = std::make_unique<GameEngine>(pack, &log);
            if (!loaded->load(bytes, err)) {
                res.crashed = true;
                res.endReason = "mid-game load failed: " + err;
                return res;
            }
            if (loaded->currentPlayer() != eng->currentPlayer() ||
                loaded->phase() != Phase::kExchange) {
                res.crashed = true;
                res.endReason = "loaded engine resumed in the wrong state";
                return res;
            }
            eng = std::move(loaded);  // unique_ptr: rebinds cleanly
            flags.reloadDone = true;
            log.info("sim: save/load at round 5 OK (" +
                     std::to_string(bytes.size()) + " bytes)");
        }
        if (eng->isCurrentPlayerAI()) {
            int aiPlayer = eng->currentPlayer();
            bool jumpThisTurn =
                !flags.cheat0JumpDone;  // cheat 0 demo on the 1st AI turn
            eng->runAiTurn([&](GameEngine& e, const std::string& step) {
                if (jumpThisTurn && step == "exchange") {
                    e.fireCheat(0);     // h.q on
                    e.pressSkipKey();   // az(): q set -> jump to state 138
                    flags.cheat0JumpDone = true;
                }
            });
            (void)aiPlayer;
        } else {
            if (!playHumanTurn(*eng, pack, log, flags)) {
                res.crashed = true;
                res.endReason = "human turn failed";
                return res;
            }
        }
        for (int p = 0; p < 3; ++p) {
            int alive = eng->territoriesOwned(p) > 0 ? 1 : 0;
            if (aliveBefore[p] && !alive) {
                ++res.eliminations;
                log.info("sim: player " + std::to_string(p) +
                         " eliminated on round " +
                         std::to_string(eng->turnCount()));
            }
            aliveBefore[p] = alive;
        }
        if (!invariantsHold(*eng, why)) {
            res.crashed = true;
            res.endReason = "invariants broken: " + why;
            return res;
        }
        if (eng->turnCount() % 25 == 0 && eng->turnCount() > 0 &&
            eng->currentPlayer() == 0 && eng->phase() == Phase::kExchange) {
            log.info("sim: round " + std::to_string(eng->turnCount()) +
                     " territories P0/P1/P2 = " +
                     std::to_string(eng->territoriesOwned(0)) + "/" +
                     std::to_string(eng->territoriesOwned(1)) + "/" +
                     std::to_string(eng->territoriesOwned(2)) +
                     " total units = " + std::to_string(totalUnits(*eng)));
        }
    }
    res.winner = eng->winner();
    res.turns = eng->turnCount();
    res.hitCap = !eng->isGameOver();
    if (eng->isGameOver()) {
        res.endReason = "player " + std::to_string(eng->winner()) +
                        " completes objective " +
                        std::to_string(eng->state()
                                           .objective[static_cast<size_t>(eng->winner())]);
    } else {
        res.endReason = "turn cap (" + std::to_string(maxTurns) +
                        ") reached, no winner yet";
    }
    return res;
}

}  // namespace

void testEngine(const DataPack& pack, Logger& log,
                const std::function<void(bool, const std::string&)>& check) {
    std::string err;
    std::string why;

    // --- 1. newGame: distribution (o.a) ------------------------------------
    {
        GameEngine eng(pack, &log);
        check(makeEngine(pack, log, eng, 12345), "engine: newGame builds");
        check(eng.phase() == Phase::kDistribute,
              "engine: newGame starts in kDistribute (first round)");
        check(eng.currentPlayer() == 0, "engine: player 0 starts first round");
        check(eng.territoriesOwned(0) == 14 &&
                  eng.territoriesOwned(1) == 14 &&
                  eng.territoriesOwned(2) == 14,
              "engine: initial distribution 14/14/14 territories (o.a)");
        int owned = eng.territoriesOwned(0) + eng.territoriesOwned(1) +
                    eng.territoriesOwned(2);
        check(owned == 42, "engine: all 42 territories owned after setup");
        check(totalUnits(eng) == 42,
              "engine: 1 unit per territory after setup (42 total)");
        check(eng.deckRows() == 44, "engine: deck has 44 rows (h.m)");
        check(eng.handSize(0) == 0 && eng.handSize(1) == 0 &&
                  eng.handSize(2) == 0,
              "engine: hands start empty");
        bool objectivesOk = true;
        for (int p = 0; p < 3; ++p) {
            int obj = eng.state().objective[static_cast<size_t>(p)];
            if (obj < 0 || obj > 19) objectivesOk = false;
        }
        check(objectivesOk, "engine: objectives assigned in 0..19 (b.d)");
        check(eng.reinforcement() == 7,
              "engine: first-round pool is base reinforcement 7 (state 152)");
    }

    // --- 2. first round ------------------------------------------------------
    {
        GameEngine eng(pack, &log);
        check(makeEngine(pack, log, eng, 12345) &&
                  finishFirstRound(eng, pack, log),
              "engine: first round completes (human + 2 AI)");
        check(totalUnits(eng) == 63,
              "engine: 42 + 3x7 units on the map after the first round");
        check(invariantsHold(eng, why),
              "engine: invariants hold after first round (" + why + ")");
    }

    // --- 3. cards: deal / mandatory exchange / first-trade value -----------
    {
        GameEngine eng(pack, &log);
        check(makeEngine(pack, log, eng, 777) &&
                  finishFirstRound(eng, pack, log),
              "cards: setup (first round done)");
        eng.fireCheat(1);  // code 1 = 1-2-3: deal 5 cards (h.o x5)
        check(eng.handSize(0) == 5, "cards: cheat 1 deals 5 cards");
        check(!eng.validSets(0).empty(),
              "cards: a 5-card hand always has a valid set (h.q)");
        check(!eng.confirmExchangeDone(err),
              "cards: full hand blocks exchange until a set is traded (126)");
        auto sets = eng.validSets(0);
        // Record the units on owned traded-card territories for the +2.
        std::vector<int> tradedTerr;
        for (int r : sets[0]) {
            int cardId = eng.state().extraRows[static_cast<size_t>(r)][0];
            int terr = eng.cardTerritory(cardId);
            if (terr >= 0) tradedTerr.push_back(terr);
        }
        std::vector<int> unitsBefore;
        for (int t : tradedTerr)
            unitsBefore.push_back(eng.state().territories[static_cast<size_t>(t)].units);
        int value = eng.tradeCards(0, sets[0][0], sets[0][1], sets[0][2], err);
        check(value == 2,
              "cards: very first trade of the game is worth 2 (e.d, r=0)");
        check(eng.state().r == 1, "cards: trade count r is 1 after trading");
        check(eng.handSize(0) == 2, "cards: hand drops to 2 after trading");
        int base = eng.baseReinforcement(0);
        check(eng.confirmExchangeDone(err),
              "cards: exchange confirms after trading (" + err + ")");
        check(eng.reinforcement() == base + 4,
              "cards: B = base + 4 (e.d prev-trade value, F set by trade)");
        bool bonusOk = true;
        for (size_t i = 0; i < tradedTerr.size(); ++i) {
            int t = tradedTerr[i];
            if (eng.owns(0, t) &&
                eng.state().territories[static_cast<size_t>(t)].units !=
                    unitsBefore[i] + 2)
                bonusOk = false;
        }
        check(bonusOk, "cards: owned traded-card territories get +2 (state 106)");
        check(eng.phase() == Phase::kDistribute,
              "cards: exchange advances to kDistribute");
        // Hand limit: deal until full, then dealCard refuses.
        GameEngine eng2(pack, &log);
        check(makeEngine(pack, log, eng2, 777) &&
                  finishFirstRound(eng2, pack, log),
              "cards: setup 2 (first round done)");
        int dealt = 0;
        for (int i = 0; i < 7; ++i)
            if (eng2.dealCard(0) >= 0) ++dealt;
        check(dealt == 5 && eng2.handSize(0) == 5,
              "cards: hand limit is 5 (dealCard refuses the 6th)");
    }

    // --- 4. battle dice: tie / win / loss (fixed-dice hook) -----------------
    {
        GameEngine eng(pack, &log);
        int from = -1, to = -1;
        check(setupBattle(eng, pack, log, 4242, from, to),
              "dice: setup (battle phase, source + target)");
        // Tie: both roll face 3 (stored 2) -- the ATTACKER loses (h.i).
        // All compared pairs tie (padding dice are 0 vs 0, also ties).
        eng.setFixedDice({2}, {2});
        std::string aerr;
        check(eng.selectAttack(from, to, aerr), "dice: selectAttack works");
        gen::BattleOutcome out = eng.attack(aerr);
        int pairs = std::min(out.attackerDice, out.defenderDice);
        check(aerr.empty() && out.attackerLosses == pairs &&
                  out.defenderLosses == 0,
              "dice: tie costs the ATTACKER a unit (h.java:9129-9133)");
    }
    {
        GameEngine eng(pack, &log);
        int from = -1, to = -1;
        check(setupBattle(eng, pack, log, 4242, from, to),
              "dice: setup 2");
        eng.setFixedDice({5, 5, 5}, {0, 0, 0});
        std::string aerr;
        check(eng.selectAttack(from, to, aerr), "dice: selectAttack 2");
        gen::BattleOutcome out = eng.attack(aerr);
        int pairs = std::min(out.attackerDice, out.defenderDice);
        check(aerr.empty() && out.attackerLosses == 0 &&
                  out.defenderLosses == pairs,
              "dice: 6s vs 1s -- defender loses every compared pair");
    }
    {
        GameEngine eng(pack, &log);
        int from = -1, to = -1;
        check(setupBattle(eng, pack, log, 4242, from, to),
              "dice: setup 3");
        eng.setFixedDice({0}, {5, 5, 5});
        std::string aerr;
        check(eng.selectAttack(from, to, aerr), "dice: selectAttack 3");
        gen::BattleOutcome out = eng.attack(aerr);
        int pairs = std::min(out.attackerDice, out.defenderDice);
        check(aerr.empty() && out.attackerLosses == pairs &&
                  out.defenderLosses == 0,
              "dice: 1 vs 6s -- attacker loses the compared pair");
    }

    // --- 5. conquest + occupation -------------------------------------------
    {
        GameEngine eng(pack, &log);
        int from = -1, to = -1;
        check(setupBattle(eng, pack, log, 99, from, to),
              "conquest: setup");
        int attBefore = eng.state().territories[static_cast<size_t>(from)].units;
        gen::BattleOutcome out;
        bool attacked = false;
        std::string aerr;
        for (int i = 0; i < 10 && !out.conquered; ++i) {
            eng.setFixedDice({5, 5, 5}, {0, 0, 0});
            if (!eng.selectAttack(from, to, aerr)) break;
            out = eng.attack(aerr);
            attacked = true;
        }
        check(attacked && aerr.empty() && out.conquered,
              "conquest: defender wiped out -> territory conquered");
        check(eng.state().territories[static_cast<size_t>(to)].owner == 0,
              "conquest: owner switches to the attacker");
        check(eng.pendingOccupation(),
              "conquest: occupation is pending (state 114)");
        check(std::find(eng.conqueredThisTurnList().begin(),
                        eng.conqueredThisTurnList().end(),
                        to) != eng.conqueredThisTurnList().end(),
              "conquest: territory listed as conquered this turn (l.s)");
        check(!eng.selectAttack(from, to, aerr),
              "conquest: cannot attack again before occupying");
        int maxW = std::max(1, std::min(out.attackerUnitsLeft - 1, 3));
        check(eng.occupy(maxW, aerr),
              "conquest: occupy " + std::to_string(maxW) + " (" + aerr + ")");
        check(eng.state().territories[static_cast<size_t>(to)].units == maxW,
              "conquest: conquered territory holds the moved units");
        check(eng.state().territories[static_cast<size_t>(from)].units ==
                  attBefore - maxW,
              "conquest: source keeps the rest (rigged dice: no losses)");
        check(!eng.pendingOccupation(), "conquest: occupation cleared");
    }

    // --- 6. skip key (az) on a human turn ------------------------------------
    {
        GameEngine eng(pack, &log);
        int from = -1, to = -1;
        check(setupBattle(eng, pack, log, 31337, from, to),
              "skip: setup (kBattle)");
        eng.pressSkipKey();  // states 107/108 -> 102 -> 120 (move phase)
        check(eng.phase() == Phase::kMove,
              "skip: skip key ends the battle phase (az 107/108)");
        eng.pressSkipKey();  // states 120-124 -> aH (end turn)
        check(eng.currentPlayer() == 1 && eng.isCurrentPlayerAI(),
              "skip: skip key ends the move phase -> next player is AI (az)");
        (void)from;
        (void)to;
    }

    // --- 7. AI turn completes -------------------------------------------------
    {
        GameEngine eng(pack, &log);
        check(advanceToAiTurn(eng, pack, log, 555),
              "ai: setup (first AI turn)");
        int steps = 0;
        bool sawExchange = false;
        bool sawDistribute = false;
        eng.runAiTurn([&](GameEngine&, const std::string& step) {
            ++steps;
            if (step == "exchange") sawExchange = true;
            if (step == "distribute") sawDistribute = true;
        });
        check(steps >= 4 && sawExchange && sawDistribute,
              "ai: runAiTurn reports exchange/distribute/... steps");
        check(eng.currentPlayer() == 2,
              "ai: AI turn advances to the next player (aI)");
        check(eng.phase() == Phase::kExchange,
              "ai: next player starts at kExchange");
        check(invariantsHold(eng, why),
              "ai: invariants hold after an AI turn (" + why + ")");
    }

    // --- 8. cheat 0: jump to state 138 vs fast-forward -----------------------
    {
        GameEngine eng(pack, &log);
        check(advanceToAiTurn(eng, pack, log, 555), "cheat0: setup (AI turn)");
        std::vector<std::string> steps;
        eng.runAiTurn([&](GameEngine& e, const std::string& step) {
            steps.push_back(step);
            if (step == "exchange") {
                e.fireCheat(0);    // h.q on
                e.pressSkipKey();  // az(): q set -> jump to state 138
            }
        });
        check(steps.size() == 1 && steps[0] == "exchange",
              "cheat0: skip key with q ON jumps straight to summary (138)");
        check(eng.currentPlayer() == 2,
              "cheat0: jump to 138 still advances to the next player");
        check(eng.flagQ(), "cheat0: cheat 0 toggles h.q on");
    }
    {
        GameEngine eng(pack, &log);
        check(advanceToAiTurn(eng, pack, log, 555), "cheat0: setup 2");
        bool sawFastForward = false;
        std::vector<std::string> steps;
        eng.runAiTurn([&](GameEngine& e, const std::string& step) {
            steps.push_back(step);
            if (step == "exchange") {
                e.pressSkipKey();  // az(): q clear -> fast-forward (v=true)
                sawFastForward = e.fastForward();
            }
        });
        check(sawFastForward,
              "cheat0: skip key with q OFF sets fast-forward (h.v)");
        check(steps.size() > 1,
              "cheat0: fast-forward does NOT skip the AI turn itself");
        check(!eng.fastForward(),
              "cheat0: fast-forward is cleared by the state-138 summary");
    }

    // --- 9. cheat 2: rigged dice ---------------------------------------------
    {
        GameEngine eng(pack, &log);
        int from = -1, to = -1;
        check(setupBattle(eng, pack, log, 4242, from, to),
              "rigged: setup");
        eng.fireCheat(2);  // code 2 = 6-6-6: gg flag
        check(eng.riggedDice(), "rigged: cheat 2 turns rigged dice on");
        std::string aerr;
        check(eng.selectAttack(from, to, aerr), "rigged: selectAttack");
        gen::BattleOutcome out = eng.attack(aerr);
        bool attAllSix = !out.attackerRolls.empty() &&
                         std::all_of(out.attackerRolls.begin(),
                                     out.attackerRolls.end(),
                                     [](int r) { return r == 5; });
        bool defNeverSix =
            std::all_of(out.defenderRolls.begin(), out.defenderRolls.end(),
                        [](int r) { return r <= 4; });
        check(aerr.empty() && attAllSix,
              "rigged: attacker always rolls 6 (stored 5, h.i gg)");
        check(defNeverSix, "rigged: defender never rolls 6 (0..4)");
        eng.fireCheat(2);
        check(!eng.riggedDice(), "rigged: cheat 2 toggles rigged dice off");
    }

    // --- 10. mod cheat 3: jump_to_state 138 ----------------------------------
    {
        check(pack.cheats.size() >= 4,
              "modcheat: example mod cheat id 3 is loaded");
        if (pack.cheats.size() >= 4) {
            check(pack.cheats[3].effectSpec.kind == "jump_to_state" &&
                      pack.cheats[3].effectSpec.state == 138,
                  "modcheat: id 3 effect_spec is jump_to_state 138");
            GameEngine eng(pack, &log);
            check(advanceToAiTurn(eng, pack, log, 555), "modcheat: setup");
            std::vector<std::string> steps;
            eng.runAiTurn([&](GameEngine& e, const std::string& step) {
                steps.push_back(step);
                if (step == "exchange") e.fireCheat(3);
            });
            check(steps.size() == 1 && steps[0] == "exchange",
                  "modcheat: mod cheat 3 jumps the AI turn to summary (138)");
            check(eng.currentPlayer() == 2,
                  "modcheat: turn advances after the mod-cheat jump");
        }
    }

    // --- 11. save/load round-trip at a turn boundary -------------------------
    {
        GameEngine eng(pack, &log);
        check(makeEngine(pack, log, eng, 2024) &&
                  finishFirstRound(eng, pack, log),
              "save: setup (turn boundary, kExchange)");
        check(eng.reinforcement() == -1,
              "save: B == -1 at the start of a turn (state 101)");
        std::vector<uint8_t> bytes;
        check(eng.save(bytes, err), "save: engine serializes (" + err + ")");
        GameEngine loaded(pack, &log);
        check(loaded.load(bytes, err), "save: engine deserializes (" + err + ")");
        const auto& a = eng.state();
        const auto& b = loaded.state();
        // Field-by-field comparison with a diagnostic naming the first
        // mismatch (a bare true/false here used to hide which field broke).
        auto fieldCheck = [&](bool ok, const std::string& name) {
            if (!ok) log.error("save: mismatch in " + name);
            return ok;
        };
        bool same = true;
        same = fieldCheck(a.playerCount == b.playerCount, "playerCount") && same;
        same = fieldCheck(a.difficulty == b.difficulty, "difficulty") && same;
        // humanPlayers (l.b) is deliberately NOT compared: it is a
        // session setting, not save state (l.java never writes it).
        same = fieldCheck(a.currentPlayer == b.currentPlayer, "currentPlayer") && same;
        same = fieldCheck(a.objective == b.objective, "objective") && same;
        same = fieldCheck(a.armySlotPerPlayer == b.armySlotPerPlayer,
                          "armySlotPerPlayer") && same;
        same = fieldCheck(a.deckPointer == b.deckPointer, "deckPointer") && same;
        same = fieldCheck(a.r == b.r, "tradeCount r") && same;
        same = fieldCheck(a.cardHands == b.cardHands, "cardHands") && same;
        same = fieldCheck(a.extraRows == b.extraRows, "extraRows (deck)") && same;
        same = fieldCheck(a.leaderId == b.leaderId, "leaderId") && same;
        same = fieldCheck(a.aiFlagI == b.aiFlagI, "aiFlagI") && same;
        same = fieldCheck(a.aiFlagJ == b.aiFlagJ, "aiFlagJ") && same;
        same = fieldCheck(a.k == b.k, "vendetta k") && same;
        for (int t = 0; t < 42; ++t) {
            if (a.territories[static_cast<size_t>(t)].owner !=
                    b.territories[static_cast<size_t>(t)].owner ||
                a.territories[static_cast<size_t>(t)].units !=
                    b.territories[static_cast<size_t>(t)].units) {
                log.error("save: mismatch in territory " + std::to_string(t));
                same = false;
            }
        }
        check(same, "save: all fields round-trip (incl. 44 deck rows)");
        // g[] is rebuilt on load as player 0 human, rest AI (l.java).
        check(b.humanPlayers == 1 && b.g[0] == 0 && b.g[1] == 1 &&
                  b.g[2] == 1,
              "save: load rebuilds human/AI as player 0 human, rest AI");
        check(loaded.phase() == Phase::kExchange &&
                  loaded.currentPlayer() == eng.currentPlayer(),
              "save: loaded engine resumes at kExchange for the same player");
        // The loaded engine keeps playing: 2 full rounds, invariants hold.
        SimFlags flags;
        bool ok = true;
        int targetTurn = loaded.turnCount() + 2;
        int guard = 0;
        while (!loaded.isGameOver() && loaded.turnCount() < targetTurn &&
               guard++ < 50) {
            if (loaded.isCurrentPlayerAI()) {
                loaded.runAiTurn();
            } else if (!playHumanTurn(loaded, pack, log, flags)) {
                ok = false;
                break;
            }
            if (!invariantsHold(loaded, why)) {
                ok = false;
                log.error("save: invariants broke after reload: " + why);
                break;
            }
        }
        check(ok, "save: loaded engine plays 2 more rounds cleanly");
    }

    // --- 12. full-game simulation --------------------------------------------
    {
        SimResult r1 = runSimGame(pack, log, 8675309, 300, false);
        check(!r1.crashed, "sim: full game runs without crashing (" +
                               r1.endReason + ")");
        check(!r1.crashed && (r1.winner >= 0 || r1.hitCap),
              "sim: game ends with a winner or hits the turn cap");
        log.info("sim: run 1 -> " + r1.endReason + " after " +
                 std::to_string(r1.turns) + " rounds, " +
                 std::to_string(r1.eliminations) + " elimination(s)");
        SimResult r2 = runSimGame(pack, log, 8675309, 300, false);
        check(!r2.crashed && r2.winner == r1.winner && r2.turns == r1.turns,
              "sim: same seed replays deterministically (winner " +
                  std::to_string(r1.winner) + ", " +
                  std::to_string(r1.turns) + " rounds)");
        SimResult r3 = runSimGame(pack, log, 13579, 300, true);
        check(!r3.crashed,
              "sim: save/load mid-game (round 5) continues cleanly (" +
                  r3.endReason + ")");
        log.info("sim: run 3 (reload, seed 13579) -> " + r3.endReason +
                 " after " + std::to_string(r3.turns) + " rounds, " +
                 std::to_string(r3.eliminations) + " elimination(s)");
    }

    // --- 13. shell tap-driver: the same game, played through ShellGame ---
    // Every human action goes through the tap API (tapTerritory /
    // tapCardSlot / pressTrade / pressPhaseAction / pressSkip) and
    // every cheat through CheatInput + fireCheat — the exact code
    // paths main_sdl.cpp uses. The policy is runSimGame's, so the
    // shell game must also finish; the winner/round count are NOT
    // asserted equal to runSimGame's: the first round differs (the
    // sim distributes the AI players' first-round troops manually,
    // while the shell lets the engine auto-distribute them in
    // maybeAdvanceFromDistribute), and the shell spreads the base
    // pool one tap at a time onto the currently weakest territory
    // instead of dumping it all on one, so the games diverge early.
    {
        // Keypad masks, K1..K5 order from cheatKeysFromPack():
        // K1=131072 K2=16384 K3=2048 K4=524288 K5=262144.
        const std::vector<int> kCheat0 = {131072, 16384, 2048};     // 3-6-9
        const std::vector<int> kCheat1 = {524288, 262144, 131072};  // 1-2-3
        const std::vector<int> kCheat2 = {16384, 16384, 16384};     // 6-6-6

        // First round, human (player 0) only, by taps: +1 per tap
        // onto the weakest owned territory, continent bonuses first.
        // The engine then auto-distributes the AI players
        // (maybeAdvanceFromDistribute) and starts player 0's turn.
        auto firstRoundByTaps = [&](ShellGame& sh) -> bool {
            GameEngine& eng = sh.engine();
            int taps = 0;
            while (eng.phase() == Phase::kDistribute &&
                   eng.currentPlayer() == 0 && taps < 500) {
                int t = -1;
                for (int c = 0; c < 6; ++c) {
                    if (eng.continentBonusRemaining(c) <= 0) continue;
                    t = weakestOwned(eng, pack, 0, false, c);
                    break;
                }
                if (t < 0) t = weakestOwned(eng, pack, 0, false);
                if (t < 0 || sh.tapTerritory(t).empty()) return false;
                ++taps;
            }
            return taps > 0 && eng.phase() == Phase::kExchange &&
                   eng.currentPlayer() == 0;
        };

        // One full game through the tap API. Returns false + reason on
        // any driver failure; the checks are done by the caller so the
        // same driver can run twice for the determinism check.
        struct ShellResult {
            bool ok = false;
            std::string fail;
            int winner = -1;
            int turns = 0;
            int eliminations = 0;
            bool gateExercised = false;
            bool cheat0 = false, cheat1 = false, cheat2 = false;
        };
        auto runShellGame = [&](uint64_t seed) -> ShellResult {
            ShellResult res;
            ShellGame shell(pack, &log);
            gen::GameConfig cfg;
            cfg.players = 3;
            cfg.humans = 1;
            cfg.difficulty = 0;
            cfg.seed = seed;
            if (!shell.startNewGame(cfg, err)) {
                res.fail = "newGame failed: " + err;
                return res;
            }
            GameEngine& eng = shell.engine();
            CheatInput cheat(pack.cheats);
            // Feed one keypad sequence exactly the way main_sdl.cpp
            // does: toggle mode ON once, CheatKey events, forward the
            // fired id to GameEngine::fireCheat. Returns the fired id.
            auto keypadFire = [&](const std::vector<int>& masks) -> int {
                if (!cheat.cheatMode())
                    cheat.onEvent({InputEventKind::CheatModeToggle}, log);
                int fired = -1;
                for (int m : masks) {
                    cheat.onEvent({InputEventKind::CheatKey, 0, 0, m}, log);
                    if (cheat.lastFiredCheatId() >= 0)
                        fired = cheat.lastFiredCheatId();
                }
                if (fired >= 0) eng.fireCheat(fired);
                return fired;
            };
            if (!firstRoundByTaps(shell)) {
                res.fail = "first round did not finish by taps";
                return res;
            }
            SimFlags flags;
            int guard = 0;
            int aliveBefore[3] = {1, 1, 1};
            while (!eng.isGameOver() && eng.turnCount() < 300) {
                if (++guard > 300 * 6 + 100) {
                    res.fail = "driver guard tripped (turn not advancing)";
                    return res;
                }
                if (eng.isCurrentPlayerAI()) {
                    bool jumpThisTurn = !flags.cheat0JumpDone;
                    std::string skipMsg;
                    shell.runAiTurn([&](GameEngine&, const std::string& step) {
                        if (jumpThisTurn && step == "exchange") {
                            if (keypadFire(kCheat0) == 0 && eng.flagQ()) {
                                skipMsg = shell.pressSkip();
                                flags.cheat0JumpDone = true;
                            }
                        }
                    });
                    if (flags.cheat0JumpDone && !res.cheat0) {
                        res.cheat0 =
                            skipMsg.find("lompat") != std::string::npos;
                        if (!res.cheat0) {
                            res.fail = "cheat 0 skip did not jump (msg: " +
                                       skipMsg + ")";
                            return res;
                        }
                    }
                } else {
                    int p = eng.currentPlayer();
                    if (eng.phase() != Phase::kExchange) {
                        res.fail = "human turn started outside kExchange";
                        return res;
                    }
                    // Cheat 1 (once): deal 5 cards via the keypad.
                    if (!flags.cheat1DealDone) {
                        if (keypadFire(kCheat1) != 1) {
                            res.fail = "cheat 1 did not fire via keypad";
                            return res;
                        }
                        flags.cheat1DealDone = true;
                        res.cheat1 = true;
                    }
                    // Mandatory-exchange gate: with a full hand SELESAI
                    // must refuse until a set is traded. (Any 5-card
                    // hand holds a valid set, so the gate can always
                    // be satisfied right afterwards.)
                    if (eng.mustExchange()) {
                        std::string msg = shell.pressPhaseAction();
                        if (msg.find("Tukar gagal") == std::string::npos) {
                            res.fail = "SELESAI accepted a full hand (msg: " +
                                       msg + ")";
                            return res;
                        }
                        res.gateExercised = true;
                    }
                    // Trade the first valid set by tapping its slots.
                    auto sets = eng.validSets(p);
                    if (!sets.empty()) {
                        const auto& hand =
                            eng.state().cardHands[static_cast<size_t>(p)];
                        int slots[3] = {-1, -1, -1};
                        for (int k = 0; k < 3; ++k)
                            for (int s = 0; s < 5; ++s)
                                if (hand[static_cast<size_t>(s)] ==
                                    sets[0][static_cast<size_t>(k)])
                                    slots[k] = s;
                        if (slots[0] < 0 || slots[1] < 0 || slots[2] < 0) {
                            res.fail = "traded set does not map to hand slots";
                            return res;
                        }
                        for (int k = 0; k < 3; ++k) shell.tapCardSlot(slots[k]);
                        std::string msg = shell.pressTrade();
                        if (msg.find("Tukar kartu") == std::string::npos) {
                            res.fail = "TUKAR failed (msg: " + msg + ")";
                            return res;
                        }
                    }
                    if (shell.pressPhaseAction().empty() ||
                        eng.phase() != Phase::kDistribute) {
                        res.fail = "SELESAI did not advance to kDistribute";
                        return res;
                    }
                    // Distribute: +1 per tap onto the weakest owned
                    // border territory (recomputed each tap); continent
                    // bonuses first (the tap driver places a bonus
                    // unit when one is pending for that continent).
                    int distGuard = 0;
                    while (eng.phase() == Phase::kDistribute) {
                        if (++distGuard > 500) {
                            res.fail = "distribute guard tripped";
                            return res;
                        }
                        int t = -1;
                        for (int c = 0; c < 6; ++c) {
                            if (eng.continentBonusRemaining(c) <= 0) continue;
                            t = weakestOwned(eng, pack, p, true, c);
                            if (t < 0) t = weakestOwned(eng, pack, p, false, c);
                            break;
                        }
                        if (t < 0) {
                            t = weakestOwned(eng, pack, p, true);
                            if (t < 0) t = weakestOwned(eng, pack, p, false);
                        }
                        if (t < 0) {
                            res.fail = "no territory to distribute to";
                            return res;
                        }
                        shell.tapTerritory(t);
                    }
                    if (eng.phase() != Phase::kBattle) {
                        res.fail = "expected kBattle after distribute";
                        return res;
                    }
                    // Battle: up to 20 attacks on weaker enemy
                    // neighbours (same policy as runSimGame).
                    for (int a = 0; a < 20 && !eng.isGameOver(); ++a) {
                        int bestFrom = -1, bestTo = -1, bestMargin = 0;
                        for (int t = 0; t < 42; ++t) {
                            if (!eng.owns(p, t)) continue;
                            int att = eng.state()
                                          .territories[static_cast<size_t>(t)]
                                          .units;
                            if (att <= 1) continue;
                            for (int n : pack.map.adjacency[static_cast<size_t>(t)]) {
                                if (eng.owns(p, n)) continue;
                                int def = eng.state()
                                              .territories[static_cast<size_t>(n)]
                                              .units;
                                if (att > def && att - def > bestMargin) {
                                    bestMargin = att - def;
                                    bestFrom = t;
                                    bestTo = n;
                                }
                            }
                        }
                        if (bestFrom < 0) break;
                        if (shell.battleFrom() != bestFrom) {
                            if (shell.battleFrom() >= 0)
                                shell.tapTerritory(shell.battleFrom());  // deselect
                            shell.tapTerritory(bestFrom);
                        }
                        bool riggedThisAttack = false;
                        if (!flags.riggedDone) {
                            if (keypadFire(kCheat2) == 2) riggedThisAttack = true;
                        }
                        std::string msg = shell.tapTerritory(bestTo);
                        if (riggedThisAttack) {
                            keypadFire(kCheat2);  // toggle rigged dice off
                            flags.riggedDone = true;
                            res.cheat2 = true;
                        }
                        if (msg.find("Serangan gagal") != std::string::npos) {
                            res.fail = "attack failed: " + msg;
                            return res;
                        }
                        // A conquest can complete the objective and end
                        // the game on the spot (checkWin inside
                        // attack): then the occupation is moot and the
                        // tap API rightly answers "Permainan selesai"
                        // instead of occupying.
                        if (eng.isGameOver()) break;
                        if (eng.pendingOccupation()) {
                            std::string occ = shell.tapTerritory(bestTo);
                            if (occ.find("Pindah") == std::string::npos) {
                                res.fail = "occupy failed: " + occ;
                                return res;
                            }
                        }
                    }
                    if (eng.isGameOver()) break;
                    shell.pressPhaseAction();  // AKHIRI SERANG
                    if (eng.phase() != Phase::kMove) {
                        res.fail = "expected kMove after endBattlePhase";
                        return res;
                    }
                    // Move: strongest interior territory -> weakest
                    // owned neighbour (same policy as runSimGame).
                    int mvFrom = -1, mvUnits = 0;
                    for (int t = 0; t < 42; ++t) {
                        if (!eng.owns(p, t)) continue;
                        if (!allNeighboursFriendly(eng, pack, p, t)) continue;
                        int movable = eng.movableUnits(t);
                        if (movable <= 0) continue;
                        int u = eng.state()
                                    .territories[static_cast<size_t>(t)]
                                    .units;
                        if (u > mvUnits) {
                            mvUnits = u;
                            mvFrom = t;
                        }
                    }
                    if (mvFrom >= 0) {
                        int mvTo = -1, fewest = INT_MAX;
                        for (int n : pack.map.adjacency[static_cast<size_t>(mvFrom)]) {
                            if (!eng.owns(p, n)) continue;
                            int u = eng.state()
                                      .territories[static_cast<size_t>(n)]
                                      .units;
                            if (u < fewest) {
                                fewest = u;
                                mvTo = n;
                            }
                        }
                        if (mvTo >= 0) {
                            shell.tapTerritory(mvFrom);
                            std::string msg = shell.tapTerritory(mvTo);
                            if (msg.find("Pindah") == std::string::npos) {
                                res.fail = "move failed: " + msg;
                                return res;
                            }
                        }
                    }
                    shell.pressPhaseAction();  // AKHIRI GILIRAN
                }
                for (int pl = 0; pl < 3; ++pl) {
                    int alive = eng.territoriesOwned(pl) > 0 ? 1 : 0;
                    if (aliveBefore[pl] && !alive) ++res.eliminations;
                    aliveBefore[pl] = alive;
                }
                if (!invariantsHold(eng, why)) {
                    res.fail = "invariants broken: " + why;
                    return res;
                }
            }
            if (!invariantsHold(eng, why)) {
                res.fail = "invariants broken at game end: " + why;
                return res;
            }
            res.winner = eng.winner();
            res.turns = eng.turnCount();
            res.ok = eng.isGameOver() && eng.winner() >= 0;
            if (!res.ok) res.fail = "turn cap reached, no winner yet";
            return res;
        };

        // One-time HUD / keypad checks on a fresh game (not the full
        // runs below): a wrong keypad sequence fires nothing, the HUD
        // lines are non-empty, and the first round is driven by taps.
        {
            ShellGame shell(pack, &log);
            gen::GameConfig cfg;
            cfg.players = 3;
            cfg.humans = 1;
            cfg.difficulty = 0;
            cfg.seed = 8675309;
            check(shell.startNewGame(cfg, err),
                  "shell: newGame builds (3P/1H/diff 0, seed 8675309)");
            GameEngine& eng = shell.engine();
            check(eng.phase() == Phase::kDistribute && eng.currentPlayer() == 0,
                  "shell: new game starts in kDistribute, player 0");
            check(shell.phaseName() == "TARUH PASUKAN",
                  "shell: phaseName is TARUH PASUKAN in kDistribute");
            check(shell.phaseActionLabel().empty(),
                  "shell: no phase-action button while distributing");
            check(!shell.statusLine1().empty() && !shell.statusLine3().empty(),
                  "shell: HUD status lines are non-empty");
            check(shell.handView()[0].row < 0, "shell: hand starts empty");
            CheatInput cheat(pack.cheats);
            cheat.onEvent({InputEventKind::CheatModeToggle}, log);
            check(cheat.cheatMode(), "shell: cheat toggle switches mode ON");
            cheat.onEvent({InputEventKind::CheatKey, 0, 0, 131072}, log);
            cheat.onEvent({InputEventKind::CheatKey, 0, 0, 131072}, log);
            check(cheat.lastFiredCheatId() < 0,
                  "shell: wrong keypad sequence (K1 K1) fires nothing");
            check(firstRoundByTaps(shell),
                  "shell: first round finishes by taps -> kExchange, player 0");
        }

        ShellResult r1 = runShellGame(8675309);
        check(r1.ok, "shell: full game through the tap API finishes" +
                         (r1.ok ? std::string("") : " (" + r1.fail + ")"));
        check(r1.ok && r1.gateExercised,
              "shell: mandatory-exchange gate exercised (SELESAI refused)");
        check(r1.ok && r1.cheat0 && r1.cheat1 && r1.cheat2,
              "shell: cheats 0/1/2 all fired via the keypad + fireCheat");
        if (r1.ok) {
            log.info("shell: run 1 -> player " + std::to_string(r1.winner) +
                     " wins after " + std::to_string(r1.turns) +
                     " rounds, " + std::to_string(r1.eliminations) +
                     " elimination(s)");
        }
        ShellResult r2 = runShellGame(8675309);
        check(r2.ok && r2.winner == r1.winner && r2.turns == r1.turns,
              "shell: same seed replays deterministically (winner " +
                  std::to_string(r1.winner) + ", " +
                  std::to_string(r1.turns) + " rounds)");
    }
}

}  // namespace aow
