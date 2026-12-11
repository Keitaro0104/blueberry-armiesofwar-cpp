// gen/win_objectives.cpp — b.java, translated. See win_objectives.h.
#include "gen/win_objectives.h"

namespace aow::gen {

bool ownsWholeContinent(const GameState& s, int player, int continent) {
    static const int kContinentSizes[6] = {4, 9, 6, 7, 4, 12};
    if (player < 0 || player >= 6 || continent < 0 || continent >= 6) return false;
    return s.continentCounts[static_cast<size_t>(player)][continent] >=
           kContinentSizes[continent];
}

namespace {
// e.c(player): does the player still own any territory?
bool playerHasAnyTerritory(const GameState& s, int player) {
    return territoriesOwned(s, player) > 0;
}

// b.c case 0-5 helper: find the player whose army slot f == N; the
// objective is complete when that player owns nothing. (l.f[] = army
// slot per player; the check iterates players and uses the first match.)
bool eliminateComplete(const GameState& s, int armySlot) {
    for (int p = 0; p < s.playerCount; ++p) {
        // b.c: l.f[player] == N (army slot per player), then !e.c(player).
        if (p < static_cast<int>(s.armySlotPerPlayer.size()) &&
            s.armySlotPerPlayer[static_cast<size_t>(p)] == armySlot) {
            return !playerHasAnyTerritory(s, p);
        }
    }
    return false;
}
}  // namespace

bool objectiveComplete(const GameState& s, int player,
                       const std::vector<TerritoryRules>& territories) {
    if (player < 0 || player >= s.playerCount) return false;
    int obj = s.objective[static_cast<size_t>(player)];
    if (obj < 0) return false;
    // NOTE: b.c() switches on l.o[player] directly (0..19). The >= 14
    // clamp in b.a() is the TEXT rule only, not the check's.
    switch (obj) {
        case 0: return eliminateComplete(s, 0);
        case 1: return eliminateComplete(s, 1);
        case 2: return eliminateComplete(s, 2);
        case 3: return eliminateComplete(s, 3);
        case 4: return eliminateComplete(s, 4);
        case 5: return eliminateComplete(s, 5);
        case 6:
            return ownsWholeContinent(s, player, 1) &&
                   ownsWholeContinent(s, player, 4);
        case 7:
            return ownsWholeContinent(s, player, 5) &&
                   ownsWholeContinent(s, player, 2);
        case 8:
            return ownsWholeContinent(s, player, 3) &&
                   ownsWholeContinent(s, player, 0) &&
                   (ownsWholeContinent(s, player, 1) ||
                    ownsWholeContinent(s, player, 2) ||
                    ownsWholeContinent(s, player, 4) ||
                    ownsWholeContinent(s, player, 5));
        case 9:
            return ownsWholeContinent(s, player, 3) &&
                   ownsWholeContinent(s, player, 4) &&
                   (ownsWholeContinent(s, player, 1) ||
                    ownsWholeContinent(s, player, 2) ||
                    ownsWholeContinent(s, player, 0) ||
                    ownsWholeContinent(s, player, 5));
        case 10:
            return ownsWholeContinent(s, player, 1) &&
                   ownsWholeContinent(s, player, 2);
        case 11:
            return ownsWholeContinent(s, player, 5) &&
                   ownsWholeContinent(s, player, 0);
        case 12:
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
            return territoriesOwned(s, player) >= 24;
        case 13:
            return territoriesOwnedWithMinUnits(territories, player, 2) >= 18;
        default:
            return false;
    }
}

int objectiveTextId(const GameState& s, int player, bool& appendSuffix) {
    int obj = s.objective[static_cast<size_t>(player)];
    int shown = obj;
    if (shown >= 14) shown = 12;  // b.a(): var1 >= 14 -> 12
    appendSuffix = (obj < 6 || obj >= 14);  // b.b(): suffix for <6 or >=14
    if (shown < 0 || shown >= 20) return -1;
    return kObjectiveTextIds[shown];
}

}  // namespace aow::gen
