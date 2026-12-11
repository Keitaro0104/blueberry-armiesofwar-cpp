// gen/rules.cpp — e.java + r.java predicates, translated. See rules.h.
#include "gen/rules.h"

#include <algorithm>

namespace aow::gen {

bool isAdjacent(int a, int b, const std::vector<std::vector<int>>& adjacency) {
    if (a < 0 || a >= static_cast<int>(adjacency.size())) return false;
    for (int nb : adjacency[static_cast<size_t>(a)]) {
        if (nb == b) return true;
    }
    return false;
}

namespace {
const TerritoryRules* at(const std::vector<TerritoryRules>& ts, int i) {
    if (i < 0 || i >= static_cast<int>(ts.size())) return nullptr;
    return &ts[static_cast<size_t>(i)];
}
}  // namespace

bool hasFriendlyNeighbor(int t, const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency) {
    const TerritoryRules* self = at(ts, t);
    if (!self) return false;
    for (int nb : adjacency[static_cast<size_t>(t)]) {
        const TerritoryRules* n = at(ts, nb);
        if (n && n->owner == self->owner) return true;
    }
    return false;
}

bool allNeighborsFriendly(int t, const std::vector<TerritoryRules>& ts,
                          const std::vector<std::vector<int>>& adjacency) {
    const TerritoryRules* self = at(ts, t);
    if (!self) return false;
    int count = 0;
    int total = static_cast<int>(adjacency[static_cast<size_t>(t)].size());
    for (int nb : adjacency[static_cast<size_t>(t)]) {
        const TerritoryRules* n = at(ts, nb);
        if (n && n->owner == self->owner) ++count;
    }
    return count >= total;
}

bool hasEnemyNeighbor(int t, const std::vector<TerritoryRules>& ts,
                      const std::vector<std::vector<int>>& adjacency) {
    const TerritoryRules* self = at(ts, t);
    if (!self) return false;
    for (int nb : adjacency[static_cast<size_t>(t)]) {
        const TerritoryRules* n = at(ts, nb);
        if (n && n->owner != self->owner) return true;
    }
    return false;
}

bool hasEnemyInContinent(int t, int continent,
                         const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency) {
    const TerritoryRules* self = at(ts, t);
    if (!self) return false;
    for (int nb : adjacency[static_cast<size_t>(t)]) {
        const TerritoryRules* n = at(ts, nb);
        if (n && n->continent == continent && n->owner != self->owner) return true;
    }
    return false;
}

int movableUnits(const TerritoryRules& t) {
    int v = t.units - t.pinned - 1;
    return v < 0 ? 0 : v;
}

int territoriesOwned(const GameState& s, int player) {
    int total = 0;
    for (int c = 0; c < 6; ++c) total += s.continentCounts[static_cast<size_t>(player)][c];
    return total;
}

int territoriesOwnedWithMinUnits(const std::vector<TerritoryRules>& ts, int player,
                                 int minUnits) {
    int count = 0;
    for (const auto& t : ts) {
        if (t.owner == player && t.units >= minUnits) ++count;
    }
    return count;
}

int continentBonus(int continent) {
    // e.a(int, l): 0->2, 1->5, 2->3, 3->5, 4->2, 5->7.
    switch (continent) {
        case 0: return 2;
        case 1: return 5;
        case 2: return 3;
        case 3: return 5;
        case 4: return 2;
        case 5: return 7;
        default: return 0;
    }
}

int continentBonusTotal(const GameState& s, int player,
                        const std::vector<int>& /*territoryContinent*/) {
    // e.c(l, var1): for each continent, if the player owns all of it
    // (b.a(var1, c) = n[player][c] >= o.c[c]), add the bonus.
    // o.c = {4, 9, 6, 7, 4, 12} (territory counts per continent).
    // n[][] is derived by GameState::recomputeCounts().
    static const int kContinentSizes[6] = {4, 9, 6, 7, 4, 12};
    int total = 0;
    for (int c = 0; c < 6; ++c) {
        if (s.continentCounts[static_cast<size_t>(player)][c] >= kContinentSizes[c]) {
            total += continentBonus(c);
        }
    }
    return total;
}

int baseReinforcement(const GameState& s, int player) {
    // e.b(l, var1): max(owned / 2, 3) — e() returns 3.
    int owned = territoriesOwned(s, player);
    return std::max(owned / 2, 3);
}

int tradeInValueNext(int exchanges) {
    // e.c(): r<5 -> 4+2r; r==5 -> 15; r>5 -> (r-1)*5.
    if (exchanges < 5) return 4 + 2 * exchanges;
    if (exchanges == 5) return 15;
    return (exchanges - 1) * 5;
}

int tradeInValuePrev(int exchanges) {
    // e.d(): same formula with (r - 1).
    return tradeInValueNext(exchanges - 1);
}

int totalReinforcement(const GameState& s, int player,
                       const std::vector<int>& territoryContinent) {
    // e.d(l, var1): base + continent bonuses + (F ? previous trade : 0).
    int total = baseReinforcement(s, player);
    total += continentBonusTotal(s, player, territoryContinent);
    if (s.cardTradeBonusFlag) total += tradeInValuePrev(s.r);
    return total;
}

bool isValidCardSet(int type0, int type1, int type2) {
    // e.a(int,int,int): all same OR all different; type 3 = wildcard.
    // (t0==t1 || t0==3 || t1==3) && (t0==t2 || t0==3 || t2==3) &&
    // (t1==t2 || t1==3 || t2==3)  OR the all-different variant.
    bool same = (type0 == type1 || type0 == 3 || type1 == 3) &&
                (type0 == type2 || type0 == 3 || type2 == 3) &&
                (type1 == type2 || type1 == 3 || type2 == 3);
    bool diff = (type0 != type1 || type0 == 3 || type1 == 3) &&
                (type0 != type2 || type0 == 3 || type2 == 3) &&
                (type1 != type2 || type1 == 3 || type2 == 3);
    return same || diff;
}

int validateAttackSource(const TerritoryRules* t, int player,
                         const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency) {
    // e.c(r, var1): null -6; not owned -8; <=1 unit -9; no enemy neighbor -10.
    if (!t) return -6;
    if (t->owner != player) return -8;
    if (t->units <= 1) return -9;
    int idx = static_cast<int>(t - ts.data());
    if (!hasEnemyNeighbor(idx, ts, adjacency)) return -10;
    return 0;
}

int validateMoveDestH(const TerritoryRules* t, int player,
                      const std::vector<TerritoryRules>& ts,
                      const std::vector<std::vector<int>>& adjacency) {
    // e.d(r, var1): null -6; not owned -12; <=1 unit -13; no movable -14;
    // no friendly neighbor (h()) -15.
    if (!t) return -6;
    if (t->owner != player) return -12;
    if (t->units <= 1) return -13;
    if (movableUnits(*t) <= 0) return -14;
    int idx = static_cast<int>(t - ts.data());
    if (!hasFriendlyNeighbor(idx, ts, adjacency)) return -15;
    return 0;
}

int validateMoveDestI(const TerritoryRules* t, int player,
                      const std::vector<TerritoryRules>& ts,
                      const std::vector<std::vector<int>>& adjacency) {
    // e.e(r, var1): same as d() but with i() (all neighbors friendly).
    if (!t) return -6;
    if (t->owner != player) return -12;
    if (t->units <= 1) return -13;
    if (movableUnits(*t) <= 0) return -14;
    int idx = static_cast<int>(t - ts.data());
    if (!allNeighborsFriendly(idx, ts, adjacency)) return -15;
    return 0;
}

int validateAttackOrMove(const TerritoryRules* from, const TerritoryRules* to,
                         int player, const std::vector<TerritoryRules>& ts,
                         const std::vector<std::vector<int>>& adjacency,
                         int fromIndex, int toIndex) {
    // e.a(r, r, var2): null -6; same 2; dest check 1 (attack) / -11 / 0.
    if (!from || !to) return -6;
    if (from == to) return 2;
    int dest = validateAttackSource(to, player, ts, adjacency);
    // NOTE: e.a() calls c(var1, var2) on the DESTINATION with the same
    // semantics as validateAttackSource (owner/units/enemy-neighbor).
    if (dest == 0) return 1;
    if (dest != -8) return dest;
    if (!isAdjacent(fromIndex, toIndex, adjacency)) return -11;
    return 0;
}

int validateMove(const TerritoryRules* from, const TerritoryRules* to, int player,
                 const std::vector<TerritoryRules>& ts,
                 const std::vector<std::vector<int>>& adjacency, int fromIndex,
                 int toIndex) {
    // e.b(r, r, var2): null -6; same 4; dest not owned -16; not adjacent:
    //   d(dest)==0 ? 3 : d(dest); adjacent: 0.
    if (!from || !to) return -6;
    if (from == to) return 4;
    if (to->owner != player) return -16;
    if (!isAdjacent(fromIndex, toIndex, adjacency)) {
        int d = validateMoveDestH(to, player, ts, adjacency);
        return d == 0 ? 3 : d;
    }
    return 0;
}

int validateContinent(int continent, const TerritoryRules* t, int player) {
    // e.a(byte, r, var2): null -6; not owned -7; wrong continent -17.
    if (!t) return -6;
    if (t->owner != player) return -7;
    if (t->continent != continent) return -17;
    return 0;
}

int validateContinentAttack(int continent, const TerritoryRules* t, int player,
                            bool flag, const std::vector<TerritoryRules>& ts,
                            const std::vector<std::vector<int>>& adjacency,
                            int tIndex) {
    // e.a(int, r, var2, boolean): continent + ownership + f() test.
    if (!t) return -6;
    if (t->owner != player) return -7;
    if (t->continent != continent) return -17;
    if (!flag && !hasEnemyNeighbor(tIndex, ts, adjacency)) return -10;
    if (flag && !hasEnemyInContinent(tIndex, continent, ts, adjacency)) return -10;
    return 0;
}

}  // namespace aow::gen
