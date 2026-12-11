// gen/game_engine.cpp -- Armies of War turn engine (Fase 2b). See header.
#include "gen/game_engine.h"

#include <algorithm>
#include <cstdint>

#include "gen/ai_tables.h"
#include "gen/card_table.h"
#include "gen/rules.h"
#include "gen/win_objectives.h"

namespace aow::gen {
namespace {

// AI leader tables (d.a/b/c, d.java:62-122). Index [E][aiIdx], aiIdx 0..4.
const int kLeaderType[3][5] = {{2, 0, 2, 0, 2}, {2, 0, 0, 1, 1}, {0, 0, 1, 1, 0}};
const bool kFlagI[3][5] = {{false, false, false, false, false},
                           {false, true, false, true, false},
                           {true, true, false, true, false}};
const bool kFlagJ[3][5] = {{false, false, false, false, false},
                           {false, true, false, false, false},
                           {true, false, true, true, true}};

// d.g(0/1/2, player) ranges by leader type (d.java:560-616). g(2) (max
// moves) depends on E instead: E0 -> 3..7, E1 -> 7, E2 -> 7..15.
const int kMaxReinforce[3][2] = {{1, 4}, {4, 6}, {1, 6}};
const int kMaxAttacks[3][2] = {{4, 8}, {2, 4}, {2, 8}};

// d.f thresholds (d.java:617-633): h.d(0,100) < threshold.
const int kFlagFThreshold[3] = {85, 40, 50};
// d.e thresholds (d.java:501-538): continent-focus override at >= %.
const int kContinentFocusThreshold[3] = {85, 50, 70};
// d.h loss-cap % ranges (d.java:634-662).
const int kLossCapPct[3][2] = {{70, 100}, {30, 70}, {30, 100}};

// o.f fixed continent orders by objective (o.java f(), cases 6-11).
const int kObjectiveContinents[6][6] = {
    {1, 4, 0, 2, 3, 5},  // 6: own SA+Oceania... (see o.f)
    {5, 2, 0, 1, 3, 4},  // 7
    {3, 0, 1, 2, 4, 5},  // 8
    {3, 4, 0, 1, 2, 5},  // 9
    {1, 2, 0, 3, 4, 5},  // 10
    {5, 0, 1, 2, 3, 4},  // 11
};

}  // namespace

uint64_t GameEngine::rngNext() const {
    // splitmix64 (deterministic; the original uses java.util.Random --
    // sequence differs, distributions match).
    uint64_t z = (rngState_ += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

int GameEngine::randRange(int lo, int hi) const {
    // h.d(lo, hi): uniform integer in [lo, hi] (inclusive).
    if (hi <= lo) return lo;
    return lo + static_cast<int>(rngNext() % static_cast<uint64_t>(hi - lo + 1));
}

int GameEngine::rollDie() const { return randRange(0, 5); }

GameEngine::GameEngine(const DataPack& pack, Logger* log)
    : pack_(pack), log_(log) {
    // Card -> territory map (h.s / o.e): entry = stringId & 0x7FFF.
    for (int card = 0; card < kCardCount; ++card) {
        int type = kCardTable[static_cast<size_t>(card)][1];
        if (type == 3) {
            cardTerritory_[static_cast<size_t>(card)] = -1;  // wildcard
            continue;
        }
        int entry = kCardTable[static_cast<size_t>(card)][0] & 0x7FFF;
        int found = -1;
        for (const auto& t : pack_.map.territories) {
            if (t.stringEntry == entry) {
                found = t.id;
                break;
            }
        }
        cardTerritory_[static_cast<size_t>(card)] = found;
    }
    // Territory -> continent lookup.
    territoryContinents_.reserve(pack_.map.territories.size());
    for (const auto& t : pack_.map.territories)
        territoryContinents_.push_back(t.continent);
}

bool GameEngine::buildAiTables(std::string& error) {
    // d.a(n): resolve the kAiStrings string ids to territory ids through
    // the pack's string_entry values, forming d[continent][slot].
    for (int cont = 0; cont < 6; ++cont) {
        for (int slot = 0; slot < 4; ++slot) {
            aiSlotTerritories_[static_cast<size_t>(cont)]
                              [static_cast<size_t>(slot)]
                                  .clear();
            for (int k = 0; k < 3; ++k) {
                int id = kAiStrings[cont][slot][k];
                if (id < 0) break;  // -1 marks the end of the cell
                int entry = id & 0x7FFF;
                int found = -1;
                for (const auto& t : pack_.map.territories) {
                    if (t.stringEntry == entry) {
                        found = t.id;
                        break;
                    }
                }
                if (found < 0) {
                    error = "AI table: string id " + std::to_string(id) +
                            " (continent " + std::to_string(cont) +
                            ", slot " + std::to_string(slot) +
                            ") does not resolve to a territory";
                    return false;
                }
                aiSlotTerritories_[static_cast<size_t>(cont)]
                                  [static_cast<size_t>(slot)]
                                      .push_back(found);
            }
        }
    }
    aiTablesBuilt_ = true;
    return true;
}

// --- small helpers ---------------------------------------------------------

int GameEngine::territoriesOwned(int player) const {
    int n = 0;
    for (const auto& t : state_.territories)
        if (t.owner == player) ++n;
    return n;
}

bool GameEngine::owns(int player, int territory) const {
    return territory >= 0 &&
           territory < static_cast<int>(state_.territories.size()) &&
           state_.territories[static_cast<size_t>(territory)].owner == player;
}

bool GameEngine::isAdjacent(int a, int b) const {
    return gen::isAdjacent(a, b, pack_.map.adjacency);
}

int GameEngine::territoryContinent(int territory) const {
    if (territory < 0 ||
        territory >= static_cast<int>(territoryContinents_.size()))
        return -1;
    return territoryContinents_[static_cast<size_t>(territory)];
}

std::vector<TerritoryRules> GameEngine::territoryRules() const {
    std::vector<TerritoryRules> out;
    out.reserve(state_.territories.size());
    for (size_t i = 0; i < state_.territories.size(); ++i) {
        TerritoryRules r;
        r.owner = state_.territories[i].owner;
        r.units = state_.territories[i].units;
        r.pinned = (i < pinned_.size()) ? pinned_[i] : 0;
        r.continent = territoryContinent(static_cast<int>(i));
        out.push_back(r);
    }
    return out;
}

void GameEngine::refreshCounts() {
    state_.recomputeCounts(territoryContinents_);
}

bool GameEngine::ownsWholeContinent(int player, int continent) const {
    if (continent < 0 || continent >= 6) return false;
    if (player < 0 || player >= 6) return false;
    int size = static_cast<int>(
        pack_.map.continents[static_cast<size_t>(continent)].territories.size());
    return state_.continentCounts[static_cast<size_t>(player)]
                                 [static_cast<size_t>(continent)] >= size;
}

int GameEngine::continentBonus(int continent) const {
    return gen::continentBonus(continent);
}

int GameEngine::baseReinforcement(int player) const {
    return gen::baseReinforcement(state_, player);
}

int GameEngine::totalReinforcement(int player) const {
    return gen::totalReinforcement(state_, player, territoryContinents_);
}

bool GameEngine::objectiveComplete(int player) const {
    return gen::objectiveComplete(state_, player, territoryRules());
}

int GameEngine::continentBonusRemaining(int continent) const {
    if (continent < 0 || continent >= 6) return 0;
    return state_.v[static_cast<size_t>(continent)];
}

int GameEngine::handSize(int player) const {
    if (player < 0 ||
        player >= static_cast<int>(state_.cardHands.size()))
        return 0;
    int n = 0;
    for (int row : state_.cardHands[static_cast<size_t>(player)])
        if (row != -1) ++n;
    return n;
}

int GameEngine::cardType(int cardId) const {
    if (cardId < 0 || cardId >= kCardCount) return -1;
    return kCardTable[static_cast<size_t>(cardId)][1];
}

int GameEngine::cardTerritory(int cardId) const {
    if (cardId < 0 || cardId >= kCardCount) return -1;
    return cardTerritory_[static_cast<size_t>(cardId)];
}

// --- objectives (b.java) ---------------------------------------------------

bool GameEngine::objectiveValid(int player, int objective, int difficulty) const {
    // b.a(int, int, int), b.java:217-271. var4 = player is human
    // (g[player] == 0); AI players get the difficulty remapped.
    bool isHuman = player >= 0 &&
                   player < static_cast<int>(state_.g.size()) &&
                   state_.g[static_cast<size_t>(player)] == 0;
    int e = difficulty;
    if (!isHuman) {
        if (e == 0) e = 2;
        else if (e == 2) e = 0;
    }
    bool ok = false;
    if (e == 0) {
        ok = objective != 8 && objective != 9 && objective != 0 &&
             objective != 1 && objective != 2 && objective != 3 &&
             objective != 4 && objective != 5 && objective != 14 &&
             objective != 15 && objective != 16 && objective != 17 &&
             objective != 18 && objective != 19;
    } else if (e == 1) {
        ok = true;
    } else {  // e == 2
        if (!state_.multiplayer && player == 0 &&
            objective == state_.armySlotPerPlayer[0]) {
            ok = false;
        } else {
            ok = objective != 12 && objective != 13;
        }
    }
    if (!isHuman && e == 2) {
        // An AI on (remapped) hard may not target a human player's slot.
        for (int p = 0; p < state_.playerCount; ++p) {
            if (state_.g[static_cast<size_t>(p)] == 0) {
                ok = ok && objective != state_.armySlotPerPlayer[static_cast<size_t>(p)];
            }
        }
    }
    if (state_.multiplayer &&
        static_cast<int>(state_.armySlotPerPlayer.size()) == state_.humanPlayers)
        return true;
    return ok;
}

void GameEngine::assignObjectives(int difficulty) {
    // b.d(E), b.java:156-216. Pool 0..13; eliminate-slot objectives are
    // only available for slots in the game; on hard single-player the
    // objectives targeting players 0 and 1 are blocked, and player 1 is
    // forced to eliminate player 0's slot.
    const int D = state_.playerCount;
    bool used[14] = {};
    for (int i = 0; i < 6; ++i) used[i] = true;  // slots 0-5 blocked...
    for (int p = 0; p < D; ++p)
        used[static_cast<size_t>(state_.armySlotPerPlayer[static_cast<size_t>(p)])] =
            false;  // ...except slots in the game
    if (!state_.multiplayer && difficulty == 2) {
        used[static_cast<size_t>(state_.armySlotPerPlayer[0])] = true;
        used[static_cast<size_t>(state_.armySlotPerPlayer[1])] = true;
    }
    for (int p = 0; p < D; ++p) {
        int obj = -1;
        bool found = false;
        if (!state_.multiplayer && difficulty == 2 && p == 1) {
            obj = state_.armySlotPerPlayer[0];
            found = true;
        } else {
            for (int tries = 0; !found && tries < 10; ++tries) {
                obj = randRange(0, 13);
                found = !used[obj] && objectiveValid(p, obj, difficulty);
            }
        }
        if (found) {
            used[obj] = true;
            if (obj == state_.armySlotPerPlayer[static_cast<size_t>(p)])
                obj += 14;  // own slot -> own-24 fallback (b.c case 16)
            state_.objective[static_cast<size_t>(p)] = obj;
        } else {
            for (int k = 0; k < 14; ++k) {
                obj = (obj + 1) % 14;
                if (!used[obj] && objectiveValid(p, obj, difficulty)) {
                    used[obj] = true;
                    if (obj == state_.armySlotPerPlayer[static_cast<size_t>(p)])
                        obj += 14;
                    state_.objective[static_cast<size_t>(p)] = obj;
                    break;
                }
            }
        }
    }
}

void GameEngine::reassignObjectivesOnElimination(int eliminated, int eliminator) {
    // b.b(eliminated, eliminator), b.java:134-155. Every player whose
    // objective was to eliminate the eliminated player's slot gets
    // objective + 14 -- except the eliminator, who already won by it.
    // l.d (objective-changed notice) is set only for a HUMAN player.
    int slot = state_.armySlotPerPlayer[static_cast<size_t>(eliminated)];
    for (int p = 0; p < state_.playerCount; ++p) {
        if (state_.objective[static_cast<size_t>(p)] == slot &&
            p != eliminator) {
            state_.objective[static_cast<size_t>(p)] += 14;
            if (state_.g[static_cast<size_t>(p)] == 0)
                state_.eliminatedFlag[static_cast<size_t>(p)] = true;
        }
    }
}

void GameEngine::eliminateIfEmpty(int player, int eliminator) {
    if (player < 0 || territoriesOwned(player) > 0) return;
    // Player owns no territories: eliminated (e.c false). Reassign
    // objectives that targeted them, then check the eliminator's win.
    reassignObjectivesOnElimination(player, eliminator);
    checkWin(eliminator);
}

void GameEngine::checkWin(int player) {
    if (winner_ >= 0 || player < 0) return;
    if (objectiveComplete(player)) {
        winner_ = player;
        phase_ = Phase::kGameOver;
        if (log_) log_->info("game over: player " + std::to_string(player) +
                             " completes objective " +
                             std::to_string(state_.objective[static_cast<size_t>(player)]));
    }
}

// --- continent priority (o.b / o.f) ----------------------------------------

std::vector<int> GameEngine::continentsByOwnership(int slot) const {
    // o.b(slot), o.java:460-475: continents sorted by how many
    // territories the player with that slot owns, most first.
    // Faithful quirk: counts[5] reads continent 4's count
    // (var1[5] = n[][4]).
    int player = -1;
    for (int p = 0; p < state_.playerCount; ++p) {
        if (state_.armySlotPerPlayer[static_cast<size_t>(p)] == slot) {
            player = p;
            break;
        }
    }
    std::vector<int> order = {0, 1, 2, 3, 4, 5};
    if (player < 0) return order;  // o.b returns null; caller falls back
    int counts[6] = {};
    for (int c = 0; c < 6; ++c)
        counts[c] =
            state_.continentCounts[static_cast<size_t>(player)][static_cast<size_t>(c)];
    counts[5] = counts[4];  // original copy-paste quirk, o.java:475
    std::stable_sort(order.begin(), order.end(),
                     [&](int a, int b) { return counts[a] > counts[b]; });
    return order;
}

std::vector<int> GameEngine::continentPriority(int player) const {
    // o.f(player), o.java f(): continent search order by objective.
    int obj = state_.objective[static_cast<size_t>(player)];
    if (obj >= 0 && obj <= 5) return continentsByOwnership(obj);
    if (obj >= 6 && obj <= 11) {
        const int* row = kObjectiveContinents[obj - 6];
        return std::vector<int>(row, row + 6);
    }
    return std::vector<int>{0, 1, 2, 3, 4, 5};  // objectives 12-19
}

// --- setup (h.java states 72/100/140, o.a, b.d, h.m) ------------------------

void GameEngine::newGame(const GameConfig& cfg) {
    const int D = cfg.players;
    const int E = cfg.difficulty;
    if (D < 2 || D > 6 || cfg.humans < 1 || cfg.humans > D || E < 0 ||
        E > 2) {
        if (log_) log_->error("newGame: bad config (players/humans/difficulty)");
        return;
    }
    std::vector<int> slots = cfg.armySlots;
    if (slots.empty()) {
        for (int i = 0; i < D; ++i) slots.push_back(i);
    }
    if (static_cast<int>(slots.size()) != D) {
        if (log_) log_->error("newGame: armySlots size must equal players");
        return;
    }
    rngState_ = cfg.seed;
    state_.reset(42);
    state_.playerCount = D;
    state_.humanPlayers = cfg.humans;
    state_.difficulty = E;
    state_.multiplayer = false;
    state_.armySlotPerPlayer = slots;
    state_.leaderId.assign(static_cast<size_t>(D), -1);
    state_.g.assign(static_cast<size_t>(D), 1);
    state_.aiFlagI.assign(static_cast<size_t>(D), false);
    state_.aiFlagJ.assign(static_cast<size_t>(D), false);
    state_.k.assign(static_cast<size_t>(D), -1);
    state_.objective.assign(static_cast<size_t>(D), -1);
    for (int p = 0; p < D; ++p) {
        bool human = p < cfg.humans;
        state_.g[static_cast<size_t>(p)] = human ? 0 : 1;
        if (!human) {
            int aiIdx = p - cfg.humans;  // d.a/b/c index among AI players
            if (aiIdx >= 0 && aiIdx < 5) {
                state_.leaderId[static_cast<size_t>(p)] =
                    kLeaderType[E][aiIdx];
                state_.aiFlagI[static_cast<size_t>(p)] = kFlagI[E][aiIdx];
                state_.aiFlagJ[static_cast<size_t>(p)] = kFlagJ[E][aiIdx];
                if (E == 2 && aiIdx == 0)
                    state_.aiFlagI[static_cast<size_t>(p)] = false;  // d.b
            }
        }
    }
    state_.currentPlayer = 0;
    currentPlayer_ = 0;
    winner_ = -1;
    turnCount_ = 0;
    flagQ_ = false;
    rigged_ = false;
    fastForward_ = false;
    aiJumpToSummary_ = false;
    pinned_.assign(42, 0);
    conqueredList_.clear();
    lastBattle_ = BattleOutcome{};
    hasFixedDice_ = false;

    assignObjectives(E);
    buildDeck();
    distributeInitialTerritories();
    refreshCounts();

    // First round (states 152/160/142-144): each player distributes the
    // base reinforcement (plus continent bonus if they own a whole
    // continent). Player 0 starts.
    firstRound_ = true;
    firstRoundNext_ = 0;
    setupFirstRoundPlayer(0);
}

void GameEngine::buildDeck() {
    // h.m(D), h.java:8086: l[row][0] = a random permutation of the 44
    // card ids (random pick + linear probe); l[row][1] = -1 (in deck).
    // Fisher-Yates gives the same uniform permutation.
    std::vector<int> ids;
    for (int i = 0; i < kCardCount; ++i) ids.push_back(i);
    for (int i = kCardCount - 1; i > 0; --i) {
        int j = randRange(0, i);
        std::swap(ids[static_cast<size_t>(i)], ids[static_cast<size_t>(j)]);
    }
    state_.extraRows.clear();
    for (int id : ids) state_.extraRows.push_back({id, -1});
    state_.deckPointer = 0;
    state_.r = 0;
    state_.cardTradeBonusFlag = false;
    state_.conqueredThisTurn = false;
    for (int p = 0; p < state_.playerCount; ++p)
        state_.cardHands[static_cast<size_t>(p)] = {-1, -1, -1, -1, -1};
}

void GameEngine::distributeInitialTerritories() {
    // o.a, o.java:241-330: 42/D territories each (remainder +1 in
    // placement order). Single-player: the player holding player 0's
    // eliminate-target slot is placed FIRST (random), then player 0
    // CLUSTERED near them (50%/35%/10% by E), then the rest (random).
    const int D = state_.playerCount;
    const int per = 42 / D;
    int rem = 42 % D;
    auto countFor = [&]() {
        int c = per;
        if (rem > 0) {
            --rem;
            ++c;
        }
        return c;
    };
    // Find player 0's eliminate target (objective 0-5 -> army slot).
    int targetPlayer = -1;
    int obj0 = state_.objective[0];
    if (obj0 >= 0 && obj0 <= 5) {
        for (int p = 0; p < D; ++p) {
            if (state_.armySlotPerPlayer[static_cast<size_t>(p)] == obj0) {
                targetPlayer = p;
                break;
            }
        }
    }
    auto place = [&](int player, int count, bool clustered) {
        std::vector<int> prio = continentPriority(player);
        int pct = state_.difficulty == 0 ? 50 : state_.difficulty == 1 ? 35 : 10;
        int clusteredCount = count * pct / 100;  // o.a: var6
        for (int i = 0; i < count; ++i) {
            std::vector<int> list;
            if (!clustered) {
                list = shuffleSplit(prio, 0);  // a(prio, 0)
            } else if (i < clusteredCount) {
                list = shuffleSplit(prio, 2);  // a(prio, 2)
            } else {
                list = shuffleSplit(prio, 2);
                std::reverse(list.begin(), list.end());  // d.a(...)
            }
            if (!assignFirstUnowned(list, player)) {
                // Fallback: any random unowned territory (unreachable in
                // practice -- the list covers all 6 continents).
                std::vector<int> free;
                for (size_t t = 0; t < state_.territories.size(); ++t)
                    if (state_.territories[t].owner < 0)
                        free.push_back(static_cast<int>(t));
                if (free.empty()) return;
                int pick = free[static_cast<size_t>(randRange(0, static_cast<int>(free.size()) - 1))];
                state_.territories[static_cast<size_t>(pick)].owner = player;
                state_.territories[static_cast<size_t>(pick)].units = 1;
            }
        }
    };
    if (targetPlayer >= 0) place(targetPlayer, countFor(), false);
    place(0, countFor(), true);
    for (int p = 1; p < D; ++p) {
        if (p == targetPlayer) continue;
        place(p, countFor(), false);
    }
}


std::vector<int> GameEngine::shuffleSplit(std::vector<int> in, int k) {
    // o.a(int[], int), o.java:476: the first k elements are a random
    // permutation of in[0..k), the rest a random permutation of in[k..).
    auto shuffleRange = [&](int from, int to) {
        for (int i = to - 1; i > from; --i) {
            int j = randRange(from, i);
            std::swap(in[static_cast<size_t>(i)], in[static_cast<size_t>(j)]);
        }
    };
    if (k > 0) shuffleRange(0, k);
    shuffleRange(k, static_cast<int>(in.size()));
    return in;
}

bool GameEngine::assignFirstUnowned(const std::vector<int>& continents,
                                    int player) {
    // o.a helper, o.java:355: scan the continent list in order; within a
    // continent, scan its territories from a random start for the first
    // unowned one and give it to the player (1 unit).
    for (int cont : continents) {
        if (cont < 0 || cont >= 6) continue;
        const auto& terrs =
            pack_.map.continents[static_cast<size_t>(cont)].territories;
        if (terrs.empty()) continue;
        int start = randRange(0, static_cast<int>(terrs.size()) - 1);
        for (size_t k = 0; k < terrs.size(); ++k) {
            int t = terrs[(static_cast<size_t>(start) + k) % terrs.size()];
            if (state_.territories[static_cast<size_t>(t)].owner < 0) {
                state_.territories[static_cast<size_t>(t)].owner = player;
                state_.territories[static_cast<size_t>(t)].units = 1;
                return true;
            }
        }
    }
    return false;
}

void GameEngine::setupFirstRoundPlayer(int player) {
    // States 152/160: B = base reinforcement; v[] = continent bonuses
    // for wholly-owned continents (state 149/150).
    currentPlayer_ = player;
    state_.currentPlayer = player;
    state_.B = baseReinforcement(player);
    state_.v.fill(0);
    for (int c = 0; c < 6; ++c) {
        if (ownsWholeContinent(player, c))
            state_.v[static_cast<size_t>(c)] = continentBonus(c);
    }
    phase_ = Phase::kDistribute;
}

void GameEngine::aiFirstRoundDistribute(int player) {
    // State 144 (AI first-round distribute): continent bonuses via d.b,
    // then the base reinforcement via d.e's second half. (First-round B
    // is the base only -- state 152 -- so no double continent bonus
    // here, unlike the normal AI turn.)
    int base = state_.B;
    aiDistributeContinentBonuses(player);
    aiDistributeRemainder(player, base);
    state_.B = 0;
    state_.v.fill(0);
}

void GameEngine::maybeAdvanceFromDistribute() {
    if (state_.B > 0) return;
    for (int c = 0; c < 6; ++c)
        if (state_.v[static_cast<size_t>(c)] > 0) return;
    if (firstRound_) {
        // Next first-round player; AI players distribute automatically.
        while (true) {
            ++firstRoundNext_;
            if (firstRoundNext_ >= state_.playerCount) {
                firstRound_ = false;
                beginTurn(0);
                return;
            }
            setupFirstRoundPlayer(firstRoundNext_);
            if (state_.g[static_cast<size_t>(firstRoundNext_)] == 1) {
                aiFirstRoundDistribute(firstRoundNext_);
                continue;  // on to the next player
            }
            return;  // human player: driver distributes
        }
    }
    beginBattle();
}

// --- cards (h.o / h.a / h.p / h.q) ------------------------------------------

int GameEngine::dealCard(int player) {
    // h.o(int), h.java:8143: first empty hand slot, then the first free
    // deck row scanning from l.q (deckPointer). Returns the row, or -1.
    if (player < 0 || player >= state_.playerCount) return -1;
    auto& hand = state_.cardHands[static_cast<size_t>(player)];
    int slot = -1;
    for (int i = 0; i < kHandSlots; ++i) {
        if (hand[static_cast<size_t>(i)] == -1) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return -1;  // hand full (5)
    for (int i = 0; i < kCardCount; ++i) {
        int row = (state_.deckPointer + i) % kCardCount;
        if (state_.extraRows[static_cast<size_t>(row)][1] == -1) {
            hand[static_cast<size_t>(slot)] = row;
            state_.extraRows[static_cast<size_t>(row)][1] = player;
            state_.deckPointer = (row + 1) % kCardCount;
            return row;
        }
    }
    return -1;  // deck exhausted
}

std::vector<std::array<int, 3>> GameEngine::validSets(int player) const {
    // h.q(int), h.java:8192: every valid triple in hand-slot order
    // (i < j < k over the 5 slots). h.j converts rows to card ids
    // (l[row][0]) before calling e.a (h.java:8227-8238).
    std::vector<std::array<int, 3>> out;
    if (player < 0 || player >= state_.playerCount) return out;
    const auto& hand = state_.cardHands[static_cast<size_t>(player)];
    for (int i = 0; i < kHandSlots; ++i) {
        for (int j = i + 1; j < kHandSlots; ++j) {
            for (int k = j + 1; k < kHandSlots; ++k) {
                int r0 = hand[static_cast<size_t>(i)];
                int r1 = hand[static_cast<size_t>(j)];
                int r2 = hand[static_cast<size_t>(k)];
                if (r0 < 0 || r1 < 0 || r2 < 0) continue;
                int c0 = state_.extraRows[static_cast<size_t>(r0)][0];
                int c1 = state_.extraRows[static_cast<size_t>(r1)][0];
                int c2 = state_.extraRows[static_cast<size_t>(r2)][0];
                if (gen::isValidCardSet(cardType(c0), cardType(c1),
                                        cardType(c2)))
                    out.push_back({r0, r1, r2});
            }
        }
    }
    return out;
}

bool GameEngine::canExchange() const {
    return !validSets(currentPlayer_).empty();
}

bool GameEngine::mustExchange() const {
    return handSize(currentPlayer_) >= kHandSlots;  // l.y, state 126
}

int GameEngine::tradeCards(int player, int row0, int row1, int row2,
                           std::string& error) {
    // h.a(int, int[]), h.java:8239-8244. The trade value is e.d() BEFORE
    // r++ (so the very first trade of the game is worth 2, not 4 --
    // see the header note). Each card's H() step returns it to the deck
    // and records whether its territory is owned (for the +2 bonus).
    if (player < 0 || player >= state_.playerCount) {
        error = "trade: bad player";
        return -1;
    }
    int rows[3] = {row0, row1, row2};
    auto& hand = state_.cardHands[static_cast<size_t>(player)];
    for (int r : rows) {
        if (r < 0 || r >= kCardCount) {
            error = "trade: bad row";
            return -1;
        }
        bool inHand = false;
        for (int h : hand)
            if (h == r) inHand = true;
        if (!inHand) {
            error = "trade: row not in hand";
            return -1;
        }
    }
    if (row0 == row1 || row1 == row2 || row0 == row2) {
        error = "trade: duplicate rows";
        return -1;
    }
    int c0 = state_.extraRows[static_cast<size_t>(row0)][0];
    int c1 = state_.extraRows[static_cast<size_t>(row1)][0];
    int c2 = state_.extraRows[static_cast<size_t>(row2)][0];
    if (!gen::isValidCardSet(cardType(c0), cardType(c1), cardType(c2))) {
        error = "trade: not a valid set";
        return -1;
    }
    int value = gen::tradeInValuePrev(state_.r);  // e.d() BEFORE r++
    // H() per card: remove from hand, return row to the deck, record
    // whether the card's territory is owned by the player.
    for (int i = 0; i < 3; ++i) {
        int row = rows[i];
        for (int s = 0; s < kHandSlots; ++s) {
            if (hand[static_cast<size_t>(s)] == row)
                hand[static_cast<size_t>(s)] = -1;
        }
        state_.extraRows[static_cast<size_t>(row)][1] = -1;
        int terr = cardTerritory(state_.extraRows[static_cast<size_t>(row)][0]);
        tradedTerritories_[static_cast<size_t>(i)] = terr;
        tradedOwned_[static_cast<size_t>(i)] =
            (terr >= 0 && owns(player, terr)) ? 1 : 0;
    }
    // aI(): compact the hand (non-empty slots first).
    int dst = 0;
    for (int s = 0; s < kHandSlots; ++s) {
        if (hand[static_cast<size_t>(s)] != -1) {
            hand[static_cast<size_t>(dst)] =
                hand[static_cast<size_t>(s)];
            ++dst;
        }
    }
    for (int s = dst; s < kHandSlots; ++s) hand[static_cast<size_t>(s)] = -1;
    state_.r++;               // trade count
    state_.cardTradeBonusFlag = true;  // l.F
    tradedThisTurn_ = true;
    return value;
}

void GameEngine::applyTradeBonuses(int player) {
    // State 106 (human) / state 127 tick (AI): each traded card whose
    // territory the player owns gets +2 units.
    (void)player;
    for (int i = 0; i < 3; ++i) {
        if (tradedOwned_[static_cast<size_t>(i)] != 1) continue;
        int terr = tradedTerritories_[static_cast<size_t>(i)];
        if (terr >= 0) state_.territories[static_cast<size_t>(terr)].units += 2;
    }
}

bool GameEngine::confirmExchangeDone(std::string& error) {
    // State 126 -> 105: B = base + (F ? prev trade : 0) (state 105
    // entry, h.java:105), owned traded-card territories +2 (state 106),
    // v[] = continent bonuses (state 146). Advances to kDistribute.
    if (phase_ != Phase::kExchange) {
        error = "exchange: wrong phase";
        return false;
    }
    if (mustExchange() && !tradedThisTurn_) {
        error = "exchange: hand is full (5 cards), trade a set first";
        return false;
    }
    state_.B = baseReinforcement(currentPlayer_);
    if (state_.cardTradeBonusFlag)
        state_.B += gen::tradeInValuePrev(state_.r);  // e.a(l) = e.d()
    applyTradeBonuses(currentPlayer_);
    state_.v.fill(0);
    for (int c = 0; c < 6; ++c) {
        if (ownsWholeContinent(currentPlayer_, c))
            state_.v[static_cast<size_t>(c)] = continentBonus(c);
    }
    tradedThisTurn_ = false;
    phase_ = Phase::kDistribute;
    return true;
}

// --- distribute (states 105/106/146-151/118) --------------------------------

bool GameEngine::distributeContinent(int continent, int territory, int count,
                                     std::string& error) {
    if (phase_ != Phase::kDistribute) {
        error = "distribute: wrong phase";
        return false;
    }
    if (continent < 0 || continent >= 6 ||
        state_.v[static_cast<size_t>(continent)] <= 0) {
        error = "distribute: no continent bonus left for that continent";
        return false;
    }
    if (!owns(currentPlayer_, territory) ||
        territoryContinent(territory) != continent) {
        error = "distribute: territory not owned in that continent";
        return false;
    }
    if (count < 1 || count > state_.v[static_cast<size_t>(continent)]) {
        error = "distribute: count out of range";
        return false;
    }
    state_.territories[static_cast<size_t>(territory)].units += count;
    state_.v[static_cast<size_t>(continent)] -= count;
    maybeAdvanceFromDistribute();
    return true;
}

bool GameEngine::distribute(int territory, int count, std::string& error) {
    if (phase_ != Phase::kDistribute) {
        error = "distribute: wrong phase";
        return false;
    }
    for (int c = 0; c < 6; ++c) {
        if (state_.v[static_cast<size_t>(c)] > 0) {
            error = "distribute: place continent bonuses first";
            return false;
        }
    }
    if (!owns(currentPlayer_, territory)) {
        error = "distribute: territory not owned";
        return false;
    }
    if (count < 1 || count > state_.B) {
        error = "distribute: count out of range";
        return false;
    }
    state_.territories[static_cast<size_t>(territory)].units += count;
    state_.B -= count;
    maybeAdvanceFromDistribute();
    return true;
}

// --- battle (states 107-116) ------------------------------------------------

void GameEngine::beginBattle() {
    battleFrom_ = -1;
    battleTo_ = -1;
    pendingOccupation_ = false;
    phase_ = Phase::kBattle;
}

bool GameEngine::selectAttack(int from, int to, std::string& error) {
    if (phase_ != Phase::kBattle) {
        error = "battle: wrong phase";
        return false;
    }
    if (pendingOccupation_) {
        error = "battle: occupy the conquered territory first";
        return false;
    }
    auto rules = territoryRules();
    const TerritoryRules* src = (from >= 0 && from < 42)
                                    ? &rules[static_cast<size_t>(from)]
                                    : nullptr;
    // e.c(r, player): owned, > 1 unit, has an enemy neighbour.
    int v = gen::validateAttackSource(src, currentPlayer_, rules,
                                      pack_.map.adjacency);
    if (v != 0) {
        error = "battle: invalid source (e.c=" + std::to_string(v) + ")";
        return false;
    }
    if (to < 0 || to >= 42 || !isAdjacent(from, to) ||
        owns(currentPlayer_, to)) {
        error = "battle: target must be an adjacent enemy territory";
        return false;
    }
    battleFrom_ = from;
    battleTo_ = to;
    return true;
}

BattleOutcome GameEngine::attack(std::string& error) {
    BattleOutcome out;
    if (phase_ != Phase::kBattle || battleFrom_ < 0 || battleTo_ < 0) {
        error = "battle: no attack selected";
        return out;
    }
    if (pendingOccupation_) {
        error = "battle: occupy the conquered territory first";
        return out;
    }
    auto& fromT = state_.territories[static_cast<size_t>(battleFrom_)];
    auto& toT = state_.territories[static_cast<size_t>(battleTo_)];
    int attUnits = fromT.units;
    int defUnits = toT.units;
    // State 110 entry (h.java:3642-3644): attacker min(units-1, 3),
    // defender min(units, 3) -- the defender may roll 3 dice, unlike
    // classic Risk.
    int attDice = std::min(attUnits - 1, 3);
    int defDice = std::min(defUnits, 3);
    out.attackerDice = attDice;
    out.defenderDice = defDice;
    std::vector<int> attRolls;
    std::vector<int> defRolls;
    if (hasFixedDice_) {
        // Test hook: exact faces (0..5) for this attack only.
        attRolls = fixedAttackerDice_;
        defRolls = fixedDefenderDice_;
        attRolls.resize(static_cast<size_t>(attDice), 0);
        defRolls.resize(static_cast<size_t>(defDice), 0);
        hasFixedDice_ = false;
    } else if (rigged_) {
        // gg (h.i, h.java:9083-9120): attacker always 6 (face), defender
        // 0-4 (never 6). Stored faces are 0..5, so 6 -> 5, 0-4 -> 0..4.
        attRolls.assign(static_cast<size_t>(attDice), 5);
        for (int i = 0; i < defDice; ++i) defRolls.push_back(randRange(0, 4));
    } else {
        for (int i = 0; i < attDice; ++i) attRolls.push_back(rollDie());
        for (int i = 0; i < defDice; ++i) defRolls.push_back(rollDie());
    }
    std::sort(attRolls.begin(), attRolls.end(), std::greater<int>());
    std::sort(defRolls.begin(), defRolls.end(), std::greater<int>());
    out.attackerRolls = attRolls;
    out.defenderRolls = defRolls;
    // h.i comparison (h.java:9129-9133): pairwise after sorting
    // descending; a tie (attacker die <= defender die) costs the
    // ATTACKER a unit (cj[0]++), otherwise the defender (cj[1]++).
    int pairs = std::min(attDice, defDice);
    for (int i = 0; i < pairs; ++i) {
        if (attRolls[static_cast<size_t>(i)] <=
            defRolls[static_cast<size_t>(i)])
            ++out.attackerLosses;
        else
            ++out.defenderLosses;
    }
    fromT.units -= out.attackerLosses;
    toT.units -= out.defenderLosses;
    out.attackerUnitsLeft = fromT.units;
    out.defenderUnitsLeft = toT.units;
    lastBattle_ = out;
    // A defender at 0 units is conquered even with no pairs compared
    // (covers the 0-unit territory edge -- see occupy()).
    if (toT.units <= 0) {
        int defender = toT.owner;
        toT.owner = currentPlayer_;
        toT.units = 0;
        out.conquered = true;
        lastBattle_.conquered = true;
        lastBattle_.defenderUnitsLeft = 0;
        state_.conqueredThisTurn = true;  // l.s
        conqueredList_.push_back(battleTo_);
        state_.k[static_cast<size_t>(defender)] = currentPlayer_;  // vendetta
        refreshCounts();
        pendingOccupation_ = true;
        eliminateIfEmpty(defender, currentPlayer_);
        if (!isGameOver()) checkWin(currentPlayer_);
    }
    return out;
}

bool GameEngine::occupy(int count, std::string& error) {
    // States 114-116: move W units into the conquered territory.
    // Human range 1..min(sourceUnits-1, 3) (state 114 entry,
    // h.java:1516: var73 = min(R.n-1, 3); W = 1 when var73 == 1).
    // Edge: conquering with 1 unit left (var73 == 0) has no valid W in
    // the original; the engine moves 1 (source drops to 0 units -- a
    // degenerate but self-healing state: the territory is attackable
    // and auto-conquered, see attack()).
    if (!pendingOccupation_) {
        error = "occupy: no conquest pending";
        return false;
    }
    auto& fromT = state_.territories[static_cast<size_t>(battleFrom_)];
    auto& toT = state_.territories[static_cast<size_t>(battleTo_)];
    int maxW = std::max(1, std::min(fromT.units - 1, 3));
    if (count < 1 || count > maxW) {
        error = "occupy: count must be 1.." + std::to_string(maxW);
        return false;
    }
    fromT.units -= count;
    toT.units += count;
    pinned_[static_cast<size_t>(battleTo_)] += count;  // h.java:4534
    pendingOccupation_ = false;
    battleFrom_ = -1;
    battleTo_ = -1;
    if (!isGameOver()) checkWin(currentPlayer_);
    return true;
}

void GameEngine::endBattlePhase() {
    // az() on states 107/108 (h.java:5390-5395): skip -> state 102
    // (phase feedback) -> state 120 (move phase).
    if (phase_ != Phase::kBattle || pendingOccupation_) return;
    battleFrom_ = -1;
    battleTo_ = -1;
    phase_ = Phase::kMove;
}

// --- move (states 120-124) --------------------------------------------------

bool GameEngine::moveUnits(int from, int to, int count, std::string& error) {
    if (phase_ != Phase::kMove) {
        error = "move: wrong phase";
        return false;
    }
    auto rules = territoryRules();
    const TerritoryRules* src = (from >= 0 && from < 42)
                                    ? &rules[static_cast<size_t>(from)]
                                    : nullptr;
    // e.d(r, player): owned, > 1 unit, movable > 0, has a friendly
    // neighbour (h()).
    int v = gen::validateMoveDestH(src, currentPlayer_, rules,
                                   pack_.map.adjacency);
    if (v != 0) {
        error = "move: invalid source (e.d=" + std::to_string(v) + ")";
        return false;
    }
    if (to < 0 || to >= 42 || !isAdjacent(from, to) ||
        !owns(currentPlayer_, to)) {
        error = "move: destination must be an adjacent owned territory";
        return false;
    }
    int movable = gen::movableUnits(rules[static_cast<size_t>(from)]);
    if (count < 1 || count > movable) {
        error = "move: count must be 1.." + std::to_string(movable);
        return false;
    }
    state_.territories[static_cast<size_t>(from)].units -= count;
    state_.territories[static_cast<size_t>(to)].units += count;
    pinned_[static_cast<size_t>(to)] += count;  // arrived units are pinned
    return true;
}

int GameEngine::movableUnits(int territory) const {
    if (territory < 0 || territory >= 42) return 0;
    return gen::movableUnits(territoryRules()[static_cast<size_t>(territory)]);
}

bool GameEngine::hasValidMoveSource() const {
    if (phase_ != Phase::kMove) return false;
    auto rules = territoryRules();
    for (int t = 0; t < 42; ++t) {
        if (gen::validateMoveDestH(&rules[static_cast<size_t>(t)],
                                   currentPlayer_, rules,
                                   pack_.map.adjacency) == 0)
            return true;
    }
    return false;
}

// --- turn advance (aH / aI) -------------------------------------------------

void GameEngine::beginTurn(int player) {
    // State 101 entry (h.java:1214-1258): reset the per-turn flags.
    // l.s (conquered) = false, w/t = -1, F = false, u = 0, p[] = 0.
    // l.q/r (deck pointer / trade count) are NOT reset.
    currentPlayer_ = player;
    state_.currentPlayer = player;
    state_.conqueredThisTurn = false;
    conqueredList_.clear();
    pinned_.assign(42, 0);
    state_.cardTradeBonusFlag = false;
    state_.B = -1;
    state_.v.fill(0);
    tradedThisTurn_ = false;
    tradedOwned_ = {-1, -1, -1};
    tradedTerritories_ = {-1, -1, -1};
    battleFrom_ = -1;
    battleTo_ = -1;
    pendingOccupation_ = false;
    phase_ = Phase::kExchange;
}

void GameEngine::endTurn() {
    // az() on states 120-124 -> aH() (h.java:5482-5511): card receive,
    // then aI() (next player). Human only; the AI path runs inside
    // runAiTurn().
    if (phase_ != Phase::kMove) return;
    if (state_.conqueredThisTurn && handSize(currentPlayer_) < kHandSlots)
        dealCard(currentPlayer_);  // state 125
    advanceToNextPlayer();
}

void GameEngine::advanceToNextPlayer() {
    // aI(): next player with territories (e.c > 0); single survivor
    // ends the game. Human -> beginTurn (kExchange); AI -> the driver
    // calls runAiTurn().
    const int D = state_.playerCount;
    int next = currentPlayer_;
    for (int step = 0; step < D; ++step) {
        next = (next + 1) % D;
        if (territoriesOwned(next) > 0) break;
    }
    if (next == currentPlayer_ || territoriesOwned(next) == 0) {
        // Only one player left alive.
        int alive = -1;
        for (int p = 0; p < D; ++p) {
            if (territoriesOwned(p) > 0) {
                if (alive >= 0) {
                    alive = -2;  // more than one alive (should not happen)
                    break;
                }
                alive = p;
            }
        }
        if (alive >= 0) {
            winner_ = alive;
            phase_ = Phase::kGameOver;
        }
        return;
    }
    if (next < currentPlayer_) ++turnCount_;
    currentPlayer_ = next;
    state_.currentPlayer = next;
    if (state_.g[static_cast<size_t>(next)] == 0) {
        beginTurn(next);  // human
    }
    // AI: the driver calls runAiTurn(); currentPlayer_ is already set.
}

void GameEngine::finishAiTurnSummary() {
    // State 138 entry (h.java:1892): F = false, v = false (fast-forward
    // off). The HUD lists the territories conquered this turn.
    state_.cardTradeBonusFlag = false;
    fastForward_ = false;
    aiJumpToSummary_ = false;
}

// --- AI (d.java + h.java states 127-138) ------------------------------------

int GameEngine::aiLeaderType(int player) const {
    return state_.leaderId[static_cast<size_t>(player)];
}

int GameEngine::aiMaxReinforceTargets(int player) const {
    // d.g(0, player): leader 0 -> 1..4, leader 1 -> 4..6, leader 2 -> 1..6.
    int lt = aiLeaderType(player);
    if (lt < 0 || lt > 2) lt = 1;
    return randRange(kMaxReinforce[lt][0], kMaxReinforce[lt][1]);
}

int GameEngine::aiMaxAttacks(int player) const {
    // d.g(1, player): leader 0 -> 4..8, leader 1 -> 2..4, leader 2 -> 2..8.
    int lt = aiLeaderType(player);
    if (lt < 0 || lt > 2) lt = 1;
    return randRange(kMaxAttacks[lt][0], kMaxAttacks[lt][1]);
}

int GameEngine::aiMaxMoves(int player) const {
    // d.g(2, player): E0 -> 3..7, E1 -> 7, E2 -> 7..15.
    (void)player;
    if (state_.difficulty == 1) return 7;
    if (state_.difficulty == 2) return randRange(7, 15);
    return randRange(3, 7);
}

bool GameEngine::aiChanceF(int player) const {
    // d.f(player), d.java:617-633: h.d(0,100) < threshold by leader.
    int lt = aiLeaderType(player);
    if (lt < 0 || lt > 2) lt = 1;
    return randRange(0, 100) < kFlagFThreshold[lt];
}

int GameEngine::aiContinentOwnedPct(int player, int continent) const {
    // b.c(player, continent), b.java:273: owned * 100 / size.
    int size = static_cast<int>(
        pack_.map.continents[static_cast<size_t>(continent)].territories.size());
    if (size <= 0) return 0;
    return state_.continentCounts[static_cast<size_t>(player)]
                                 [static_cast<size_t>(continent)] *
           100 / size;
}

int GameEngine::aiWeakestContinent(int player) const {
    // d.i(player), d.java:539-554: continent with the lowest owned %
    // (must be < 100); -1 when all are complete.
    int best = -1;
    int bestPct = 101;
    for (int c = 0; c < 6; ++c) {
        int pct = aiContinentOwnedPct(player, c);
        if (pct < 100 && pct < bestPct) {
            best = c;
            bestPct = pct;
        }
    }
    return best;
}

bool GameEngine::aiWantsContinentFocus(int player, int& continent) const {
    // d.e(player), d.java:501-538: the incompletely-owned continent
    // with the highest owned % wins when it reaches the leader
    // threshold (85/50/70).
    int lt = aiLeaderType(player);
    if (lt < 0 || lt > 2) lt = 1;
    int best = -1;
    int bestPct = -1;
    for (int c = 0; c < 6; ++c) {
        int owned =
            state_.continentCounts[static_cast<size_t>(player)][static_cast<size_t>(c)];
        int size = static_cast<int>(
            pack_.map.continents[static_cast<size_t>(c)].territories.size());
        int pct = size > 0 ? owned * 100 / size : 0;
        if (owned != size && pct > bestPct) {
            best = c;
            bestPct = pct;
        }
    }
    if (best >= 0 && bestPct >= kContinentFocusThreshold[lt]) {
        continent = best;
        return true;
    }
    return false;
}

int GameEngine::aiTargetContinent(int player) const {
    // d.h(player), d.java:337-500: which continent the AI reinforces
    // toward. Hunt branch (l.j): a continent a HUMAN player owns
    // (90% accept). Vendetta branch (l.i + l.k): the slot of the player
    // who last took your territory, when the f() chance roll passes.
    // Then the objective switch, then the d.e() focus override.
    int result = -1;
    if (state_.aiFlagJ[static_cast<size_t>(player)]) {
        int start = randRange(0, state_.playerCount - 1);
        for (int k = 0; k < state_.playerCount; ++k) {
            int p = (start + k) % state_.playerCount;
            if (state_.g[static_cast<size_t>(p)] != 0) continue;  // humans only
            int cStart = randRange(0, 5);
            for (int m = 0; m < 6; ++m) {
                int c = (cStart + m) % 6;
                if (ownsWholeContinent(p, c)) {
                    if (randRange(0, 100) <= 90) return c;
                    k = state_.playerCount;  // break both loops
                    break;
                }
            }
        }
    }
    int obj = state_.objective[static_cast<size_t>(player)];
    int target = state_.k[static_cast<size_t>(player)];
    if (state_.aiFlagI[static_cast<size_t>(player)] && target != -1 &&
        territoriesOwned(target) > 0 && aiChanceF(player))
        obj = state_.armySlotPerPlayer[static_cast<size_t>(target)];
    auto bestOf = [&](std::vector<int> candidates) {
        // Highest owned % among candidates (< 100), first wins ties.
        int best = candidates[0];
        int bestPct = aiContinentOwnedPct(player, best);
        for (size_t i = 1; i < candidates.size(); ++i) {
            int pct = aiContinentOwnedPct(player, candidates[i]);
            if (pct < 100 && pct > bestPct) {
                best = candidates[i];
                bestPct = pct;
            }
        }
        return best;
    };
    switch (obj) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5: {
            // d.j(slot): most-owned continent of the target player.
            auto order = continentsByOwnership(obj);
            result = order.empty() ? -1 : order[0];
            break;
        }
        case 6:
            result = bestOf({1, 4});
            break;
        case 7:
            result = bestOf({5, 2});
            break;
        case 8: {
            result = bestOf({3, 0});
            if (aiContinentOwnedPct(player, 3) >= 100 &&
                aiContinentOwnedPct(player, 0) >= 100)
                result = aiWeakestContinent(player);
            break;
        }
        case 9: {
            result = bestOf({3, 4});
            if (aiContinentOwnedPct(player, 3) >= 100 &&
                aiContinentOwnedPct(player, 4) >= 100)
                result = aiWeakestContinent(player);
            break;
        }
        case 10:
            result = bestOf({1, 2});
            break;
        case 11:
            result = bestOf({5, 0});
            break;
        default:  // objectives 12-19
            result = aiWeakestContinent(player);
            break;
    }
    int focus = -1;
    if (aiWantsContinentFocus(player, focus)) result = focus;
    return result;
}

int GameEngine::aiPhaseForContinent(int player, int continent) const {
    // d.f(player, continent), d.java:322-336: first phase whose [0]
    // continent the player owns >= 1 territory in; 5 when none match.
    for (int phase = 0; phase < 6; ++phase) {
        int c = kAiWeights[static_cast<size_t>(continent)][static_cast<size_t>(phase)][0];
        if (state_.continentCounts[static_cast<size_t>(player)][static_cast<size_t>(c)] > 0)
            return phase;
    }
    return 5;
}

bool GameEngine::aiObjective13Mode(int player) const {
    // d(player), d.java:318: objective 13 and owns >= 18 territories.
    return state_.objective[static_cast<size_t>(player)] == 13 &&
           territoriesOwned(player) >= 18;
}

std::vector<int> GameEngine::aiDistributeTargets(int player) const {
    // d.c(player), d.java:243-317: where the AI places reinforcement.
    std::vector<int> out;
    if (aiObjective13Mode(player)) {
        // Up to 18 owned territories with <= 1 unit, map order.
        for (int t = 0; t < 42 && static_cast<int>(out.size()) < 18; ++t) {
            if (owns(player, t) &&
                state_.territories[static_cast<size_t>(t)].units <= 1)
                out.push_back(t);
        }
        return out;
    }
    int count = aiMaxReinforceTargets(player);
    int cont = aiTargetContinent(player);
    if (cont < 0) return out;
    int phase = aiPhaseForContinent(player, cont);
    int first = kAiWeights[static_cast<size_t>(cont)][static_cast<size_t>(phase)][0];
    if (phase != 0) {
        // Route part: owned territories from d[first][random slot].
        const auto& entry =
            kAiWeights[static_cast<size_t>(cont)][static_cast<size_t>(phase)];
        if (entry.size() > 1) {
            int slot = entry[static_cast<size_t>(randRange(1, static_cast<int>(entry.size()) - 1))];
            const auto& list =
                aiSlotTerritories_[static_cast<size_t>(first)][static_cast<size_t>(slot)];
            for (int t : list) {
                if (owns(player, t)) {
                    out.push_back(t);
                    if (static_cast<int>(out.size()) >= count) return out;
                }
            }
        }
    }
    // Fallback: owned territories in continent `first` with an enemy
    // neighbour in that same continent (e.a(r) == 0, e.java:48).
    auto rules = territoryRules();
    for (int t = 0; t < 42; ++t) {
        if (owns(player, t) && territoryContinent(t) == first &&
            gen::hasEnemyInContinent(t, first, rules, pack_.map.adjacency)) {
            out.push_back(t);
            if (static_cast<int>(out.size()) >= count) return out;
        }
    }
    return out;
}

void GameEngine::aiDistributeContinentBonuses(int player) {
    // d.b(player), d.java:155-161: for each wholly-owned continent,
    // distribute its bonus via d.d.
    for (int c = 0; c < 6; ++c) {
        if (ownsWholeContinent(player, c)) aiDistributeContinent(player, c);
    }
}

void GameEngine::aiDistributeContinent(int player, int continent) {
    // d.d(player, continent), d.java:163-207: place the continent bonus
    // over the d[continent][slot] territory lists (4 slots, random
    // start phase + random start index), 1..remaining units each, at
    // most g(0, player) territories; leftover goes to the last touched.
    int bonus = continentBonus(continent);
    int maxTerr = aiMaxReinforceTargets(player);
    int startPhase = randRange(0, 4);  // h.d(0, 4)
    int placed = 0;
    int lastTerr = -1;
    for (int k = 0; k < 4; ++k) {
        int phase = (k + startPhase) % 4;
        const auto& list =
            aiSlotTerritories_[static_cast<size_t>(continent)][static_cast<size_t>(phase)];
        if (list.empty()) continue;
        int startIdx = randRange(0, static_cast<int>(list.size()));  // h.d(0, len)
        for (size_t m = 0; m < list.size(); ++m) {
            int t = list[(static_cast<size_t>(startIdx) + m) % list.size()];
            int add = randRange(1, bonus);
            state_.territories[static_cast<size_t>(t)].units += add;
            lastTerr = t;
            bonus -= add;
            if (bonus <= 0) return;
            if (++placed >= maxTerr) {
                if (bonus > 0 && lastTerr >= 0)
                    state_.territories[static_cast<size_t>(lastTerr)].units += bonus;
                return;
            }
        }
    }
    if (bonus > 0 && lastTerr >= 0)
        state_.territories[static_cast<size_t>(lastTerr)].units += bonus;
}

void GameEngine::aiDistributeRemainder(int player, int units) {
    // d.e(player, units) second half, d.java:208-242: distribute the
    // remaining reinforcement over the d.c() targets (1 unit each in
    // objective-13 mode, else 1..remaining); leftover to the first.
    auto targets = aiDistributeTargets(player);
    if (targets.empty()) return;
    bool big = aiObjective13Mode(player);
    for (int t : targets) {
        int add = big ? 1 : randRange(1, units);
        state_.territories[static_cast<size_t>(t)].units += add;
        units -= add;
        if (units <= 0) return;
    }
    if (units > 0)
        state_.territories[static_cast<size_t>(targets[0])].units += units;
}

bool GameEngine::aiAttackPredicate(int from, int to) const {
    // h.c(from, to), h.java:6537: adjacent, different owner, and --
    // when the attacker has <= threshold units (20, or 10 on E=2) --
    // at least 1.5x the defender's units.
    if (from < 0 || to < 0 || from >= 42 || to >= 42) return false;
    if (!isAdjacent(from, to)) return false;
    int ownerFrom = state_.territories[static_cast<size_t>(from)].owner;
    int ownerTo = state_.territories[static_cast<size_t>(to)].owner;
    if (ownerFrom < 0 || ownerFrom == ownerTo) return false;
    int att = state_.territories[static_cast<size_t>(from)].units;
    int def = state_.territories[static_cast<size_t>(to)].units;
    int threshold = state_.difficulty == 2 ? 10 : 20;
    if (att <= threshold) return att + att / 2 >= def;
    return true;
}

int GameEngine::aiAttackSource(int player) const {
    // h(), h.java:6489-6501: first territory (map order) owned by the
    // player with > 1 unit and an attackable neighbour (h(int)).
    for (int t = 0; t < 42; ++t) {
        if (!owns(player, t)) continue;
        if (state_.territories[static_cast<size_t>(t)].units <= 1) continue;
        for (int n : pack_.map.adjacency[static_cast<size_t>(t)]) {
            if (aiAttackPredicate(t, n)) return t;
        }
    }
    return -1;
}

int GameEngine::aiAttackDest(int player, int source) const {
    // h.i(), h.java:6503-6514: first neighbour (adjacency order) where
    // c(source, neighbour) holds.
    (void)player;
    for (int n : pack_.map.adjacency[static_cast<size_t>(source)]) {
        if (aiAttackPredicate(source, n)) return n;
    }
    return -1;
}

int GameEngine::aiAutoResolveLossCap(int player, int attUnits) const {
    // d.h(player, units), d.java:634-662: (units-1) * pct / 100 with a
    // random pct by leader (70-100 / 30-70 / 30-100), minimum 1.
    int lt = aiLeaderType(player);
    if (lt < 0 || lt > 2) lt = 1;
    int pct = randRange(kLossCapPct[lt][0], kLossCapPct[lt][1]);
    int cap = (attUnits - 1) * pct / 100;
    return std::max(1, cap);
}

int GameEngine::aiOccupationMove(int player, int attUnits) const {
    // d.i(player, units), d.java:663-682: leader 0 -> min(units-1, 3);
    // leader 1 -> min(var4, units-var4); leader 2 -> random 1..var4.
    // Edge (attUnits == 1): leader 0/1 return 0; leader 2 would call
    // h.d(1, 0) in the original (a crash) -- the engine returns 1.
    int var4 = std::min(attUnits - 1, 3);
    int lt = aiLeaderType(player);
    if (lt == 0) return var4;
    if (lt == 1) return std::min(var4, attUnits - var4);
    if (var4 < 1) return 1;
    return randRange(1, var4);
}

void GameEngine::aiMove(int player) {
    // d.a(player), d.java:124-153: up to g(2, player) moves; each scans
    // from a random start for a territory whose neighbours are ALL
    // friendly (e.e / i()), then moves ALL movable units
    // (n - p - 1) to a random neighbour (pinned at the destination).
    int maxMoves = aiMaxMoves(player);
    int done = 0;
    int start = randRange(0, 41);
    auto rules = territoryRules();
    for (int k = 0; k < 42; ++k) {
        int t = (k + start) % 42;
        if (gen::validateMoveDestI(&rules[static_cast<size_t>(t)], player,
                                   rules, pack_.map.adjacency) != 0)
            continue;
        int movable = gen::movableUnits(rules[static_cast<size_t>(t)]);
        if (movable <= 0) continue;
        const auto& neigh = pack_.map.adjacency[static_cast<size_t>(t)];
        if (neigh.empty()) continue;
        int dest = neigh[static_cast<size_t>(randRange(0, static_cast<int>(neigh.size()) - 1))];
        state_.territories[static_cast<size_t>(t)].units -= movable;
        state_.territories[static_cast<size_t>(dest)].units += movable;
        pinned_[static_cast<size_t>(dest)] += movable;
        if (++done >= maxMoves) return;
    }
}

void GameEngine::runAiTurn(
    const std::function<void(GameEngine&, const std::string&)>& onStep) {
    // States 127-138 + aI. The current player must be AI.
    int player = currentPlayer_;
    if (state_.g[static_cast<size_t>(player)] == 0) return;  // not AI
    auto step = [&](const std::string& name) {
        if (onStep) onStep(*this, name);
    };
    beginTurn(player);  // state 101 reset (phase kExchange, transient)
    // 127 exchange: B = total reinforcement (e.d -- F is false here, so
    // base + continent); trade the first valid set, +2 immediately.
    int bonus = totalReinforcement(player);
    auto sets = validSets(player);
    if (!sets.empty()) {
        std::string err;
        int value = tradeCards(player, sets[0][0], sets[0][1], sets[0][2], err);
        if (value >= 0) {
            bonus += value;
            applyTradeBonuses(player);
        }
    }
    step("exchange");
    if (aiJumpToSummary_) {
        finishAiTurnSummary();
        advanceToNextPlayer();
        return;
    }
    // 128 distribute: d.e(player, B) -- continent bonuses via d.b
    // (NOTE the faithful double-count: B already includes the
    // continent bonus from e.d, and d.b places it again -- see the
    // header note and TODO.md), then the remainder over d.c() targets.
    aiDistributeContinentBonuses(player);
    aiDistributeRemainder(player, bonus);
    state_.B = 0;
    state_.v.fill(0);
    step("distribute");
    if (aiJumpToSummary_) {
        finishAiTurnSummary();
        advanceToNextPlayer();
        return;
    }
    // 129-132 battle loop: up to g(1, player) attacks, auto-resolved
    // by h.j (h.java:9147): while attacker losses < cap and defender
    // losses < defender units, the defender loses with probability
    // a[E]% (37/42/48), else the attacker loses.
    int maxAttacks = aiMaxAttacks(player);
    int attacks = 0;
    while (true) {
        int src = aiAttackSource(player);
        if (src < 0) break;
        int dst = aiAttackDest(player, src);
        if (dst < 0) break;
        if (++attacks > maxAttacks) break;
        int attUnits = state_.territories[static_cast<size_t>(src)].units;
        int defUnits = state_.territories[static_cast<size_t>(dst)].units;
        int cap = aiAutoResolveLossCap(player, attUnits);
        int attLoss = 0;
        int defLoss = 0;
        while (attLoss < cap && defLoss < defUnits) {
            if (randRange(0, 99) < kAutoResolveWinPct[state_.difficulty])
                ++defLoss;
            else
                ++attLoss;
        }
        auto& srcT = state_.territories[static_cast<size_t>(src)];
        auto& dstT = state_.territories[static_cast<size_t>(dst)];
        srcT.units -= attLoss;
        dstT.units -= defLoss;
        lastBattle_ = BattleOutcome{};
        lastBattle_.attackerLosses = attLoss;
        lastBattle_.defenderLosses = defLoss;
        lastBattle_.attackerUnitsLeft = srcT.units;
        lastBattle_.defenderUnitsLeft = dstT.units;
        if (dstT.units <= 0) {
            int defender = dstT.owner;
            dstT.owner = player;
            dstT.units = 0;
            lastBattle_.conquered = true;
            state_.conqueredThisTurn = true;
            conqueredList_.push_back(dst);
            state_.k[static_cast<size_t>(defender)] = player;
            refreshCounts();
            // 133-135 occupation: W = d.i(player, attacker units left).
            int w = aiOccupationMove(player, srcT.units);
            if (w > srcT.units) w = srcT.units;
            srcT.units -= w;
            dstT.units += w;
            pinned_[static_cast<size_t>(dst)] += w;
            eliminateIfEmpty(defender, player);
            if (isGameOver()) return;
            checkWin(player);
            if (isGameOver()) return;
        }
        step("attack");
        if (aiJumpToSummary_) break;
    }
    if (aiJumpToSummary_) {
        finishAiTurnSummary();
        advanceToNextPlayer();
        return;
    }
    // 136 move: d.a(player).
    aiMove(player);
    step("move");
    if (aiJumpToSummary_) {
        finishAiTurnSummary();
        advanceToNextPlayer();
        return;
    }
    // 137 / aH: deal a card when the AI conquered this turn.
    if (state_.conqueredThisTurn && handSize(player) < kHandSlots)
        dealCard(player);
    step("card");
    // 138 summary, then aI (next player).
    finishAiTurnSummary();
    advanceToNextPlayer();
}

// --- cheats (q.java effects) ------------------------------------------------

void GameEngine::fireCheat(int cheatId) {
    // Apply a cheat code's effect_spec from the data pack.
    if (cheatId < 0 || cheatId >= static_cast<int>(pack_.cheats.size())) {
        if (log_) log_->info("cheat: unknown id " + std::to_string(cheatId));
        return;
    }
    const Cheat& cheat = pack_.cheats[static_cast<size_t>(cheatId)];
    const CheatEffectSpec& spec = cheat.effectSpec;
    if (spec.kind == "toggle_flag" && spec.flag == "q") {
        flagQ_ = !flagQ_;
        if (log_) log_->info("cheat " + std::to_string(cheatId) +
                             ": h.q -> " + std::string(flagQ_ ? "true" : "false"));
    } else if (spec.kind == "deal_cards") {
        int dealt = 0;
        for (int i = 0; i < spec.count; ++i) {
            if (dealCard(currentPlayer_) >= 0) ++dealt;
        }
        if (log_) log_->info("cheat " + std::to_string(cheatId) + ": dealt " +
                             std::to_string(dealt) + " card(s) to player " +
                             std::to_string(currentPlayer_));
    } else if (spec.kind == "toggle_rigged_dice") {
        rigged_ = !rigged_;
        if (log_) log_->info("cheat " + std::to_string(cheatId) +
                             ": rigged dice -> " +
                             std::string(rigged_ ? "ON" : "OFF"));
    } else if (spec.kind == "jump_to_state" && spec.state == 138) {
        // az() q branch (h.java:5444): only during an AI turn, and not
        // in states 138/199/200. On a human turn it is ignored.
        if (isCurrentPlayerAI() && !isGameOver()) {
            aiJumpToSummary_ = true;
            if (log_) log_->info("cheat " + std::to_string(cheatId) +
                                 ": jump to state 138 requested (AI turn)");
        } else if (log_) {
            log_->info("cheat " + std::to_string(cheatId) +
                       ": jump to 138 ignored (not an AI turn)");
        }
    } else {
        if (log_) log_->info("cheat " + std::to_string(cheatId) +
                             ": no engine effect (" + spec.kind + ")");
    }
}

void GameEngine::pressSkipKey() {
    // az(), h.java:5321-5512. Human turn: battle phase -> move phase
    // (107/108), move phase -> end turn (120-124). AI turn: q set ->
    // jump to state 138; q clear -> fast-forward (v = true).
    if (isGameOver()) return;
    if (!isCurrentPlayerAI()) {
        if (phase_ == Phase::kBattle) {
            endBattlePhase();
        } else if (phase_ == Phase::kMove) {
            endTurn();
        }
        return;
    }
    if (flagQ_) {
        aiJumpToSummary_ = true;
    } else {
        fastForward_ = true;
    }
}

// --- test hooks ---------------------------------------------------------------

void GameEngine::setFixedDice(std::vector<int> attacker,
                              std::vector<int> defender) {
    fixedAttackerDice_ = attacker;
    fixedDefenderDice_ = defender;
    hasFixedDice_ = true;
}

void GameEngine::clearFixedDice() {
    fixedAttackerDice_.clear();
    fixedDefenderDice_.clear();
    hasFixedDice_ = false;
}

// --- save/load ------------------------------------------------------------------

bool GameEngine::save(std::vector<uint8_t>& out, std::string& error) const {
    GameState copy = state_;
    copy.currentPlayer = currentPlayer_;
    return copy.save(out, error);
}

bool GameEngine::load(const std::vector<uint8_t>& bytes, std::string& error) {
    GameState loaded;
    if (!loaded.load(bytes, error, kCardCount)) return false;
    state_ = loaded;
    currentPlayer_ = state_.currentPlayer;
    // g[] (human/AI) is not serialized (l.java); the original rebuilds
    // it on load as player 0 human, the rest AI. humanPlayers (l.b) is
    // a session setting, not save state -- it is reset to match.
    state_.humanPlayers = 1;
    for (int p = 0; p < state_.playerCount; ++p)
        state_.g[static_cast<size_t>(p)] = (p == 0) ? 0 : 1;
    refreshCounts();
    // Phase is not saved (the original resumes at the saved turn):
    // armies still to place -> kDistribute, else start of the turn.
    bool pending = state_.B > 0;
    for (int c = 0; c < 6; ++c)
        if (state_.v[static_cast<size_t>(c)] > 0) pending = true;
    phase_ = pending ? Phase::kDistribute : Phase::kExchange;
    // Runtime-only flags reset (h statics / unserialized fields).
    flagQ_ = false;
    rigged_ = false;
    fastForward_ = false;
    aiJumpToSummary_ = false;
    pinned_.assign(42, 0);
    conqueredList_.clear();
    battleFrom_ = -1;
    battleTo_ = -1;
    pendingOccupation_ = false;
    lastBattle_ = BattleOutcome{};
    winner_ = -1;
    turnCount_ = 0;  // not serialized
    firstRound_ = false;
    firstRoundNext_ = 0;
    // A save made after a win restores as game over.
    for (int p = 0; p < state_.playerCount; ++p) {
        if (territoriesOwned(p) > 0 && objectiveComplete(p)) {
            winner_ = p;
            phase_ = Phase::kGameOver;
            break;
        }
    }
    return true;
}

}  // namespace aow::gen
