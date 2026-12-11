// gen/rules.h — Mechanical translation of e.java (rule checks) + the
// territory predicates of r.java it depends on.
//
// Sources: e.java (288 lines), r.java a()/h()/i()/j()/f() (r.java:615-677).
// All functions return the ORIGINAL numeric codes; 0 = allowed/valid.
// Error codes (e.java, verbatim):
//   -6  null territory            -12  dest not owned (move)
//   -7  not owned by player       -13  dest has <= 1 unit
//   -8  source not owned (attack) -14  no movable units
//   -9  source has <= 1 unit      -15  dest fails h()/i() neighbor test
//   -10 source has no enemy       -16  dest not owned (move, b())
//       neighbor (j() false)      -17  wrong continent (y != expected)
//   -11 not adjacent
// Positive returns: 1 = attack allowed (a()), 2 = same territory (a()),
// 3 = move allowed via d() (b()), 4 = same territory (b()).
//
// r.java predicates (translated, using the map adjacency from map.json):
//   isAdjacent(a, b)  = r.a(): b is in a's neighbor list (k[]).
//   hasFriendlyNeighbor(t) = r.h(): a neighbor shares t's owner.
//   allNeighborsFriendly(t) = r.i(): friendly neighbors >= all neighbors.
//   hasEnemyNeighbor(t)    = r.j(): a neighbor has a different owner.
//   hasEnemyInContinent(t, c) = r.f(c): a neighbor in continent c is enemy.
//
// Movable units: e.a(r) = n - p - 1, clamped to >= 0 (p = units that
// must stay; the exact meaning of r.p lives in r.java's setup code).
// The TerritoryState here carries `pinned` = r.p.
#pragma once
#include <vector>

#include "gen/save_state.h"

namespace aow::gen {

struct TerritoryRules {
    int owner = -1;      // r.w
    int units = 0;       // r.n
    int pinned = 0;      // r.p (units that must stay; see header note)
    int continent = -1;  // r.y
};

// --- r.java predicates (operate on the adjacency table from map.json) ------
bool isAdjacent(int a, int b, const std::vector<std::vector<int>>& adjacency);
bool hasFriendlyNeighbor(int t, const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency);
bool allNeighborsFriendly(int t, const std::vector<TerritoryRules>& ts,
                          const std::vector<std::vector<int>>& adjacency);
bool hasEnemyNeighbor(int t, const std::vector<TerritoryRules>& ts,
                      const std::vector<std::vector<int>>& adjacency);
bool hasEnemyInContinent(int t, int continent,
                         const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency);

// e.a(r): movable units = n - p - 1, clamped to >= 0.
int movableUnits(const TerritoryRules& t);

// --- e.java counting / reinforcement ---------------------------------------
// e.a(l, var1): total territories owned by player var1 (sum of n[][0..5]).
int territoriesOwned(const GameState& s, int player);
// e.a(l, var1, var2): territories owned by var1 with >= var2 units.
int territoriesOwnedWithMinUnits(const std::vector<TerritoryRules>& ts, int player,
                                 int minUnits);
// e.a(l, var1) continent bonus: 0->2, 1->5, 2->3, 3->5, 4->2, 5->7.
int continentBonus(int continent);
// e.c(l, var1): sum of continent bonuses for whole continents owned.
int continentBonusTotal(const GameState& s, int player,
                        const std::vector<int>& territoryContinent);
// e.b(l, var1): base reinforcement = max(owned / 2, 3).
int baseReinforcement(const GameState& s, int player);
// e.d(l, var1): total = base + continent bonuses + (F ? previous trade : 0).
int totalReinforcement(const GameState& s, int player,
                       const std::vector<int>& territoryContinent);

// e.c(l): NEXT trade-in value. e.d(): PREVIOUS trade-in value (r - 1).
// Sequence (rules.json cards): k<5 -> 4+2k; k==5 -> 15; k>5 -> (k-1)*5.
int tradeInValueNext(int exchanges);
int tradeInValuePrev(int exchanges);

// e.a(int,int,int): 3 cards form a set if all the same type OR all
// different; type 3 = wildcard (matches anything). Types come from
// h.ay[][1] (card type table, Fase 2b — here passed in as plain ints).
bool isValidCardSet(int type0, int type1, int type2);

// e.a(): hand slots = 5. e.b(): cards per set = 3.
inline constexpr int kHandSlots = 5;
inline constexpr int kCardsPerSet = 3;

// --- e.java move / battle validation (exact control flow) ------------------
// e.c(r, player): attack-SOURCE check: 0 ok, -6/-8/-9/-10.
int validateAttackSource(const TerritoryRules* t, int player,
                         const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency);
// e.d(r, player): move-DEST check (h()): 0 ok, -6/-12/-13/-14/-15.
int validateMoveDestH(const TerritoryRules* t, int player,
                      const std::vector<TerritoryRules>& ts,
                      const std::vector<std::vector<int>>& adjacency);
// e.e(r, player): move-DEST check (i()): 0 ok, -6/-12/-13/-14/-15.
int validateMoveDestI(const TerritoryRules* t, int player,
                      const std::vector<TerritoryRules>& ts,
                      const std::vector<std::vector<int>>& adjacency);
// e.a(r, r, player): attack-or-move check: 1 / 0 / 2 same,
//   -6/-7/-8/-9/-10/-11. NOTE: whether 1 means "attack" and 0 means
//   "move" (or the reverse) is decided at the call site in h.java
//   (ST_BATTLE_* states) — Fase 2b. The numeric flow is translated
//   exactly; no meaning is claimed here.
int validateAttackOrMove(const TerritoryRules* from, const TerritoryRules* to,
                         int player, const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency,
                         int fromIndex, int toIndex);
// e.b(r, r, player): move check: 0 ok, 3 ok-via-d(), 4 same,
//   -6/-12/-13/-14/-15/-16.
int validateMove(const TerritoryRules* from, const TerritoryRules* to, int player,
                 const std::vector<TerritoryRules>& ts,
                 const std::vector<std::vector<int>>& adjacency, int fromIndex,
                 int toIndex);
// e.a(byte, r, player): continent check: 0 ok, -6/-7/-17.
int validateContinent(int continent, const TerritoryRules* t, int player);
// e.a(int, r, player, bool): full check incl. f() neighbor-continent test:
//   0 ok, -6/-7/-10/-17.
int validateContinentAttack(int continent, const TerritoryRules* t, int player,
                            bool flag, const std::vector<TerritoryRules>& ts,
                            const std::vector<std::vector<int>>& adjacency,
                            int tIndex);

}  // namespace aow::gen
