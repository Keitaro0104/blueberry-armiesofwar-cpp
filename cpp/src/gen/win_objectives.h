// gen/win_objectives.h — Mechanical translation of b.java (win objectives).
//
// b.java holds the 20 objective string ids (a[]) and the check function
// c(int) plus the text helpers a(int)/b(int). Objective indices are the
// player's assigned objective (l.o[player], 0..19).
//
// Check logic (b.c, verbatim):
//   0-5:  the player with army slot f==N has no territories left
//          (e.c(player) == false, i.e. territoriesOwned == 0).
//          NOTE the known quirk (rules.json _todo): the TEXT for these
//          objectives names a DIFFERENT army slot than the check uses
//          (e.g. objective 0 checks slot 0 but the text says "Destroy
//          the Green Army." = slot 1). The check and the text are both
//          reproduced exactly as in the original — the rewrite is faithful,
//          it does not "fix" the mismatch.
//   6:    own all of continents 1 and 4.   7:  continents 5 and 2.
//   8:    continent 3 and 0 and (1 or 2 or 4 or 5).
//   9:    continent 3 and 4 and (1 or 2 or 0 or 5).
//   10:   continents 1 and 2.              11: continents 5 and 0.
//   12,14-19: own >= 24 territories total.
//   13:   own >= 18 territories with >= 2 units each.
// "Own all of a continent" = b.a(player, c): n[player][c] >= o.c[c]
// with o.c = {4, 9, 6, 7, 4, 12}.
//
// The objective TEXT comes from rules.json win_objectives (string ids in
// b.a[]), not from this file — this header only implements the check.
#pragma once
#include <vector>

#include "gen/rules.h"
#include "gen/save_state.h"

namespace aow::gen {

// b.a[]: the 20 objective text string ids (570360113, ...). Kept for
// reference; the loader resolves them through strings.json instead.
inline constexpr int kObjectiveTextIds[20] = {
    570360113, 570360142, 570360269, 570360445, 570360393, 570360097,
    570360320, 570360116, 570360167, 570360411, 570360070, 570360327,
    570360367, 570360214, 570360113, 570360142, 570360269, 570360445,
    570360393, 570360097,
};

// b.a(player, continent): player owns the whole continent.
bool ownsWholeContinent(const GameState& s, int player, int continent);

// b.c(player): has the player completed their assigned objective
// (l.o[player])? `territories` carries owner/units per territory.
bool objectiveComplete(const GameState& s, int player,
                       const std::vector<TerritoryRules>& territories);

// b.b(player): objective text for a player, with the suffix appended for
// objectives < 6 or >= 14 (h.Z(570360434)). The caller supplies the
// resolver from string id -> text (strings.json); this function only
// implements the suffix rule. Returns the base text id.
int objectiveTextId(const GameState& s, int player, bool& appendSuffix);

}  // namespace aow::gen
