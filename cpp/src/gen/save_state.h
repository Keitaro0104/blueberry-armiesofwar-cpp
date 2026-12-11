// gen/save_state.h — Mechanical translation of l.java (saved game state).
//
// l.java is the singleton holding the whole game state. Field names below
// are the readable renames; the original one-letter names are kept in
// comments. Serialization order in save()/load() is EXACTLY the order in
// l.a(DataOutputStream, int) / l.a(DataInputStream) — big-endian, Java
// DataOutputStream semantics (writeInt/writeBoolean/writeByte).
//
// Two documented assumptions (the fields are allocated/filled by h.java,
// not by l.java itself):
//   * extraRows (l.l): int[][2] rows; the row count is set by the engine
//     (h.m allocates aC = 44 rows at new game). save() writes rows as
//     stored; load() reads exactly extraRowCount rows (pass kCardCount
//     = 44 when the state has a deck, 0 for a deck-less state).
//   * engineInts d/f/e and currentPlayer (h.ad) are engine globals in the
//     original (h.java); they ride along in the save blob, so they live
//     here. Their exact gameplay meaning is still in h.java (Fase 2b).
//   * flags18 (h.an(0..17)): 18 engine flags, serialized as booleans.
//     Their individual meanings are in h.java (Fase 2b).
//   * cardHands (l.m): [player][5] card ids (e.a() = 5 hand slots).
//   * continentCounts (l.n): int[6 players][6 continents], DERIVED from
//     territory ownership — recomputeCounts() rebuilds it; it is not stored
//     in the save blob (the loader recomputes it the same way, l.java
//     load loop over a.a).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace aow::gen {

struct TerritoryState {
    int owner = -1;  // r.w: army slot owning the territory (-1 = none)
    int units = 0;   // r.n: unit count
};

struct GameState {
    // l.D: player count (default 3). l.b: human players (default 2).
    int playerCount = 3;
    int humanPlayers = 2;
    // l.E: difficulty (0/1/2, indexes d.a/b/c AI tables). l.H: multiplayer.
    int difficulty = 0;
    bool multiplayer = false;
    // l.c[6]: pool of chosen army slots (-1 = unset). Not serialized;
    // the per-player army slot is l.f (armySlotPerPlayer below).
    std::array<int, 6> chosenArmySlots{-1, -1, -1, -1, -1, -1};
    // l.d[6]: per-player boolean flags (set by b.b() on elimination).
    std::array<bool, 6> eliminatedFlag{false, false, false, false, false, false};
    // l.f[]: army slot per player (this is what b.c cases 0-5 compare
    // against the objective's target army slot). l.h[]: leader id.
    std::vector<int> armySlotPerPlayer;
    std::vector<int> leaderId;
    // l.g[]: 0 = human player, 1 = AI player (h.g(), h.java:6486).
    // NOT serialized; load() rebuilds it as player 0 human, rest AI.
    std::vector<int> g;
    // l.i[] / l.j[]: per-player AI behaviour flags (NOT is-human/is-AI --
    // the earlier field names were wrong). Set at setup from the d.b /
    // d.c tables (h.java:948/950/972/974): i[] = d.b(E, aiIdx) enables
    // the "vendetta" branch of d.h (target the player who last took
    // your territory, l.k[]); j[] = d.c(E, aiIdx) enables the "hunt"
    // branch (target a random owned continent). Both false for humans.
    // Human-vs-AI is l.g[] (0 = human, 1 = AI; h.g(), h.java:6486),
    // which is NOT serialized -- load() rebuilds it as player 0 human,
    // rest AI (correct for single-player; the engine fixes it up from
    // the session config after load).
    std::vector<bool> aiFlagI;
    std::vector<bool> aiFlagJ;
    // l.k[]: per-player int, init -1.
    std::vector<int> k;
    // l.o[]: win objective per player (index into b.a, 0..19).
    std::vector<int> objective;
    // l.m[player][5]: card hand (DECK ROW indices 0..43, -1 = empty slot --
    // h.o stores the row; the card id of a row is l[row][0], h.r).
    std::vector<std::array<int, 5>> cardHands;
    // l.l: extra int[][2] rows (engine-allocated; see header note).
    std::vector<std::array<int, 2>> extraRows;
    // l.a: the territory list (42 widgets, r objects).
    std::vector<TerritoryState> territories;
    // l.n[6][6]: territories owned per player per continent (DERIVED).
    std::array<std::array<int, 6>, 6> continentCounts{};
    // l.p[42]: per-territory boolean flags.
    std::vector<bool> territoryFlags;
    // l.q: deck scan pointer -- next row h.o deals from (h.java:8143).
    // NOT a trade counter (the earlier field name "tradeCount" was wrong).
    int deckPointer = 0;
    // l.r: trade count (e.d / h.a, h.java:8239-8244; h.m sets 0 at new
    // game, l.b() defaults -1).
    int r = -1;
    // l.s: "conquered a territory this turn" -- set at h.java:1508/1550/
    // 1562/1832/1847/1858, reset at turn start (h.java:1220), read by
    // e.a(int) (e.java:226). NOT "cards enabled" (earlier name was wrong).
    bool conqueredThisTurn = false;
    // l.t: (engine). l.u: byte. l.v[6]: per-continent ints.
    int t = -1;
    int8_t u = 0;
    std::array<int, 6> v{0, 0, 0, 0, 0, 0};
    // l.w: (engine, -1). l.x[]: per-player ints. l.y: bool. l.z: String.
    int w = -1;
    std::vector<int> x;
    bool y = false;
    std::string z;
    // l.A / l.B: ints. l.C: bool (set when any of the 18 flags is true).
    int A = -1;
    int B = -1;
    bool C = false;
    // l.F: card-trade reinforcement bonus flag. l.G: int.
    bool cardTradeBonusFlag = false;
    int G = 0;
    // Engine globals riding in the save blob (h.java).
    int currentPlayer = 0;  // h.ad: player index whose turn it is
    int engineD = 0;        // h.d (meaning in h.java — Fase 2b)
    int engineF = 0;        // h.f (meaning in h.java — Fase 2b)
    int engineE = 0;        // h.e (meaning in h.java — Fase 2b)
    int savedParam = 0;     // the `var2` parameter of l.a(out, var2)

    void reset(int territoryCount = 42);  // l.b(): defaults (D=3, b=2, ...)
    void recomputeCounts(const std::vector<int>& territoryContinent);
    // 18 engine flags (h.an(0..17)) — kept as a plain array; meanings in
    // h.java (Fase 2b).
    std::array<bool, 18> engineFlags{};

    // Exact-format serialization (l.a(DataOutputStream, int)). load()
    // reads exactly extraRowCount deck rows (l.l) before the territory
    // block; pass 44 (kCardCount) for a state with a deck, 0 otherwise.
    // Returns false + error on I/O failure (never on game-logic grounds).
    bool save(std::vector<uint8_t>& out, std::string& error) const;
    bool load(const std::vector<uint8_t>& bytes, std::string& error,
              int extraRowCount = 0);
};

// The 18 engine-flag indices (h.an(i)) as serialized. Meanings are in
// h.java; the indices are recorded here so save/load stays aligned.
inline constexpr int kEngineFlagCount = 18;

}  // namespace aow::gen
