// gen/game_engine.h -- Armies of War turn engine (Fase 2b).
//
// Translates the turn logic of h.java (state machine), e.java (rules),
// b.java (objectives), d.java (AI) and q.java (cheat detector effects)
// into a headless, testable engine. No rendering, no audio, no input
// devices: the driver (tests / a future SDL shell) calls actions, the
// engine enforces the rules and advances the state machine.
//
// Original state numbers are kept in comments (ST_* names from h.java).
// The engine's phases collapse the 149 raw states to the observable
// turn flow: exchange -> distribute (continent bonus, then armies) ->
// battle -> move -> (card) -> next player. AI turns run synchronously
// inside runAiTurn() (states 127-138 + aI).
//
// RNG: the rewrite's own splitmix64, seeded by the caller. The original
// uses java.util.Random (h.cm); the sequence differs, the distributions
// and the algorithms consuming the draws match (h.d(a,b) = uniform
// integer in [a,b], dice = h.d(0,5)).
//
// Save/load: the engine serializes through gen::GameState (l.java
// format). The deck (l.l, 44 rows) IS included -- load() passes the row
// count (kCardCount). Runtime-only flags (h.q cheat toggle, gg rigged
// dice, v fast-forward, pinned units r.p) are NOT in the save blob,
// exactly like the original (h statics / unserialized fields), and
// reset to false/0 on load.
//
// Fidelity notes (all traced, see the .cpp):
//   * Dice tie: attacker loses (h.i, h.java:9129-9133).
//   * Trade value e.d() is computed BEFORE r++ (h.a, h.java:8239-8244),
//     so the very first trade of the game is worth 2, not 4
//     (e.d with r=0 -> 4+2*(-1)); later trades follow 4,6,8,10,12,15,
//     25,30,35... (e.c/e.d, e.java:231-256).
//   * The AI receives the continent bonus TWICE: once inside B (e.d at
//     state 127 entry, h.java:1724-1725) and once via d.b inside d.e
//     (d.java:208-209). Implemented faithfully; likely an original
//     quirk -- see TODO.md.
//   * o.b's continent sort copies continent 4's count into slot 5
//     (o.java:475: var1[5] = n[][4]). Replicated faithfully.
//   * A 5-card hand ALWAYS has a valid set (pigeonhole over 3 types +
//     wildcard), so the mandatory-exchange rule (hand == 5) can never
//     deadlock.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game_data.h"
#include "gen/rules.h"
#include "gen/save_state.h"

namespace aow::gen {

enum class Phase {
    kSetup,       // before newGame()
    kExchange,    // ST_EXCHANGE_CARD (126): human may trade before armies
    kDistribute,  // ST_DISTRIBUTE_ARMY (118/142) incl. continent bonus (146-151)
    kBattle,      // ST_BATTLE_SELECT_SOURCE (107) .. ST_BATTLE_RESULT (111-113)
    kMove,        // ST_MOVE_UNITS_SELECT_SOURCE (120) .. (124)
    kGameOver,    // ST_GAME_OVER (199/200)
};

struct BattleOutcome {
    int attackerDice = 0;
    int defenderDice = 0;
    std::vector<int> attackerRolls;  // sorted descending, face values 0..5
    std::vector<int> defenderRolls;  // sorted descending
    int attackerLosses = 0;          // cj[0]: attacker units lost
    int defenderLosses = 0;          // cj[1]: defender units lost
    bool conquered = false;
    int attackerUnitsLeft = 0;
    int defenderUnitsLeft = 0;
};

struct GameConfig {
    int players = 3;       // D: 2..6 (armies in play)
    int humans = 1;        // b: 1..players; single-player default 1
    int difficulty = 0;    // E: 0/1/2 (indexes the d.a/b/c AI tables)
    std::vector<int> armySlots;  // per player; empty = 0..players-1
    uint64_t seed = 0;     // RNG seed (deterministic replays)
};

class GameEngine {
public:
    explicit GameEngine(const DataPack& pack, Logger* log = nullptr);

    // Build the AI d[continent][slot] territory lists (d.a(n)): resolve
    // the kAiStrings string ids through the pack's string_entry values.
    // Returns false + error if any id cannot be resolved.
    bool buildAiTables(std::string& error);

    void newGame(const GameConfig& cfg);

    // --- observable state -------------------------------------------------
    Phase phase() const { return phase_; }
    int currentPlayer() const { return currentPlayer_; }
    bool isCurrentPlayerAI() const {
        return currentPlayer_ >= 0 &&
               currentPlayer_ < static_cast<int>(state_.g.size()) &&
               state_.g[static_cast<size_t>(currentPlayer_)] == 1;
    }
    const GameState& state() const { return state_; }
    GameState& state() { return state_; }
    // Reinforcement still to place this phase (l.B).
    int reinforcement() const { return state_.B; }
    // Continent bonus still to place for a continent (l.v[]).
    int continentBonusRemaining(int continent) const;
    // Hand full (5 cards) -> exchange is mandatory (l.y, state 126).
    bool mustExchange() const;
    // A valid set exists in the hand (e.b, h.p).
    bool canExchange() const;
    bool isGameOver() const { return phase_ == Phase::kGameOver; }
    int winner() const { return winner_; }
    int turnCount() const { return turnCount_; }
    bool flagQ() const { return flagQ_; }        // h.q (cheat 0 toggle)
    bool riggedDice() const { return rigged_; }  // gg (cheat 2 toggle)
    bool fastForward() const { return fastForward_; }  // h.v
    const BattleOutcome& lastBattle() const { return lastBattle_; }
    // Territories conquered by the current player this turn (state 138
    // summary lists them; h.b(F) centres the map on one).
    const std::vector<int>& conqueredThisTurnList() const {
        return conqueredList_;
    }
    int handSize(int player) const;
    int cardType(int cardId) const;       // ay[cardId][1]
    int cardTerritory(int cardId) const;  // territory id, or -1 (wildcard)
    int deckRows() const { return static_cast<int>(state_.extraRows.size()); }

    // --- cards (h.o / h.a / h.p / h.q) -------------------------------------
    // Deal one card to a player (h.o, h.java:8143). Returns the deck row,
    // or -1 when the hand is full (5) or the deck is exhausted.
    int dealCard(int player);
    // All valid sets in a hand, as deck-row triples in hand-slot order
    // (h.q, h.java:8192). The AI trades the first one.
    std::vector<std::array<int, 3>> validSets(int player) const;
    // Trade three cards (deck rows from validSets). Returns the trade
    // value (e.d() BEFORE r++ -- see header note) or -1 + error when
    // the rows are not a valid set. Applies: cards return to the deck,
    // hand compacts (h.aI), r++, F=true, owned card territories are
    // recorded for the +2 bonus applied by confirmExchangeDone().
    int tradeCards(int player, int row0, int row1, int row2,
                   std::string& error);
    // Finish the exchange phase (state 126 -> 105): B = base + (F ? prev
    // trade : 0), owned traded-card territories +2 (state 106), v[] =
    // continent bonuses (state 146). Advances to kDistribute. Fails
    // (false + error) when the phase is wrong or a mandatory exchange
    // (hand == 5) has not been made yet.
    bool confirmExchangeDone(std::string& error);

    // --- distribute (states 105/106/146-151/118) --------------------------
    bool distributeContinent(int continent, int territory, int count,
                             std::string& error);
    bool distribute(int territory, int count, std::string& error);

    // --- battle (states 107-116) ------------------------------------------
    bool selectAttack(int from, int to, std::string& error);
    // Roll dice and apply casualties (h.i, h.java:9083-9133). On
    // conquest the caller MUST call occupy() before any other battle
    // action. Returns the outcome; on error (no selection, wrong
    // phase) returns a default outcome + error text.
    BattleOutcome attack(std::string& error);
    // Move W units into a conquered territory (states 114-116):
    // 1..min(sourceUnits-1, 3) for a human, d.i for the AI.
    bool occupy(int count, std::string& error);
    bool pendingOccupation() const { return pendingOccupation_; }
    // End the battle phase (az() on states 107/108 -> 102 -> 120).
    void endBattlePhase();

    // --- move (states 120-124) --------------------------------------------
    bool moveUnits(int from, int to, int count, std::string& error);
    int movableUnits(int territory) const;  // e.a(r): units - pinned - 1
    bool hasValidMoveSource() const;  // e.d(r, player) == 0 anywhere
    // End the move phase: card receive (aH) + next player (aI).
    void endTurn();

    // --- AI (states 127-138) ----------------------------------------------
    // Run the current player's full AI turn synchronously. onStep, when
    // given, is called after each sub-step ("exchange", "distribute",
    // "attack", "move", "card") with the engine and the step name --
    // the caller may call pressSkipKey() / fireCheat() from it to
    // exercise the cheat-0 jump mid-turn. Ends with the next player's
    // turn (human -> kExchange, AI -> its runAiTurn, none left ->
    // kGameOver).
    void runAiTurn(
        const std::function<void(GameEngine&, const std::string&)>& onStep = {});

    // --- cheats (q.java effects, wired to the engine) ---------------------
    // Apply a cheat code's effect_spec from the data pack.
    void fireCheat(int cheatId);
    // The skip key (az(), h.java:5321-5512): on a human turn it ends the
    // battle phase (107/108) or the move phase (120-124); during an AI
    // turn it jumps to state 138 when q is set, else fast-forwards.
    void pressSkipKey();
    void setFlagQ(bool v) { flagQ_ = v; }

    // --- test hooks ---------------------------------------------------------
    // Force exact dice faces (0..5) for the next attack() only. Test-only:
    // the SDL shell never uses it.
    void setFixedDice(std::vector<int> attacker, std::vector<int> defender);
    void clearFixedDice();

    // --- save/load (l.java format, deck rows included) ---------------------
    bool save(std::vector<uint8_t>& out, std::string& error) const;
    bool load(const std::vector<uint8_t>& bytes, std::string& error);

    // --- read-only queries (also used by UI drivers and tests) ------------
    int territoriesOwned(int player) const;
    bool owns(int player, int territory) const;
    bool isAdjacent(int a, int b) const;
    int territoryContinent(int territory) const;
    bool ownsWholeContinent(int player, int continent) const;
    int baseReinforcement(int player) const;
    int totalReinforcement(int player) const;  // e.d(l, player)

private:
    // -- helpers ------------------------------------------------------------
    std::vector<TerritoryRules> territoryRules() const;
    void refreshCounts();
    int continentBonus(int continent) const;
    bool objectiveComplete(int player) const;  // b.c
    bool objectiveValid(int player, int objective, int difficulty) const;
    void assignObjectives(int difficulty);  // b.d(E)
    void reassignObjectivesOnElimination(int eliminated, int eliminator);
    void eliminateIfEmpty(int player, int eliminator);
    void checkWin(int player);
    void beginTurn(int player);      // state 101 entry
    void beginBattle();              // state 107 entry
    void advanceToNextPlayer();      // aI()
    void finishAiTurnSummary();      // state 138 entry (F=false, v=false)
    void maybeAdvanceFromDistribute();
    void setupFirstRoundPlayer(int player);
    void aiFirstRoundDistribute(int player);
    void buildDeck();                   // h.m(D)
    void distributeInitialTerritories();  // o.a
    std::vector<int> shuffleSplit(std::vector<int> in, int k);
    bool assignFirstUnowned(const std::vector<int>& continents, int player);
    void applyTradeBonuses(int player);  // state 106 / AI 127 tick (+2)
    // AI helpers (d.java)
    int aiLeaderType(int player) const;  // l.h[player]
    int aiMaxReinforceTargets(int player) const;  // d.g(0, player)
    int aiMaxAttacks(int player) const;           // d.g(1, player)
    int aiMaxMoves(int player) const;             // d.g(2, player)
    bool aiChanceF(int player) const;             // d.f(player)
    int aiContinentOwnedPct(int player, int continent) const;  // b.c(int,int)
    int aiWeakestContinent(int player) const;     // d.i(player)
    bool aiWantsContinentFocus(int player, int& continent) const;  // d.e(int)
    int aiTargetContinent(int player) const;      // d.h(player)
    int aiPhaseForContinent(int player, int continent) const;  // d.f(int,int)
    bool aiObjective13Mode(int player) const;     // d(player)
    std::vector<int> aiDistributeTargets(int player) const;  // d.c(player)
    void aiDistributeContinentBonuses(int player);  // d.b(player)
    void aiDistributeContinent(int player, int continent);  // d.d(int,int)
    void aiDistributeRemainder(int player, int units);  // d.e 2nd half
    bool aiAttackPredicate(int from, int to) const;  // h.c(int,int)
    int aiAttackSource(int player) const;   // d.h() picker (battle source)
    int aiAttackDest(int player, int source) const;  // d.i() picker
    int aiAutoResolveLossCap(int player, int attUnits) const;  // d.h(int,int)
    int aiOccupationMove(int player, int attUnits) const;      // d.i(int,int)
    void aiMove(int player);  // d.a(player)
    // o.a / o.b / o.f helpers
    std::vector<int> continentPriority(int player) const;  // o.f(player)
    std::vector<int> continentsByOwnership(int slot) const;  // o.b(slot)
    int randRange(int lo, int hi) const;  // h.d(lo, hi), inclusive
    int rollDie() const;                  // h.d(0, 5) -- one die face 0..5

    const DataPack& pack_;
    Logger* log_ = nullptr;
    GameState state_;
    Phase phase_ = Phase::kSetup;
    int currentPlayer_ = 0;
    int winner_ = -1;
    int turnCount_ = 0;
    // Continent-bonus distribution cursor (l.v[] lives in state_.v).
    // -- cheat / runtime flags (h statics, NOT serialized) --
    bool flagQ_ = false;       // h.q
    bool rigged_ = false;      // gg (h.i); gh is debug-menu-only, not modelled
    bool fastForward_ = false;  // h.v
    bool aiJumpToSummary_ = false;  // set by pressSkipKey/fireCheat mid-AI-turn
    // -- battle state (h.R / h.U) --
    int battleFrom_ = -1;
    int battleTo_ = -1;
    bool pendingOccupation_ = false;
    BattleOutcome lastBattle_;
    std::vector<int> conqueredList_;  // territories taken this turn
    // -- move pinning (r.p: reset at turn start, h.java:1228) --
    std::vector<int> pinned_;
    // -- exchange bookkeeping (h.x[] owned-card flags) --
    std::array<int, 3> tradedOwned_{-1, -1, -1};
    std::array<int, 3> tradedTerritories_{-1, -1, -1};
    bool tradedThisTurn_ = false;
    // -- first round (states 152/160/142-144) --
    bool firstRound_ = false;
    int firstRoundNext_ = 0;
    // -- AI d[continent][slot] territory lists (d.a(n)) --
    std::array<std::array<std::vector<int>, 4>, 6> aiSlotTerritories_{};
    bool aiTablesBuilt_ = false;
    // Territory -> continent lookup (r.y), from the data pack.
    std::vector<int> territoryContinents_;
    // -- deck: card id -> territory id (-1 wildcard), built from ay --
    std::array<int, 44> cardTerritory_{};
    // -- RNG --
    mutable uint64_t rngState_ = 0;
    uint64_t rngNext() const;
    // -- test hooks --
    std::vector<int> fixedAttackerDice_;
    std::vector<int> fixedDefenderDice_;
    bool hasFixedDice_ = false;
};

}  // namespace aow::gen
