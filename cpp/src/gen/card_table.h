// gen/card_table.h -- Mechanical translation of h.java ay (card deck table).
//
// ay[44] = {stringId, type} per card. Types: 0/1/2 = the three card
// suits (14 cards each); 3 = wildcard (2 cards, both string id
// 570360138). A card maps to a territory via its string id:
// entry = stringId & 0x7FFF matches the territory's string_entry
// in map.json (h.s: wildcard -> o.b.length = 42 = "no territory";
// otherwise o.e(stringId) -> territory index). Verified: the 42
// non-wildcard cards map to 42 DISTINCT territories.
//
// The deck (h.m, h.java:8086) is a random permutation of the 44 card
// ids: l[row][0] = card id, l[row][1] = owner (-1 = in deck). Hands
// (l.m) store ROW indices, not card ids; the card id of a row is
// l[row][0] (h.r) and its type is ay[cardId][1] (h.j converts rows
// to card ids before calling e.a -- h.java:8227-8238).
#pragma once
#include <array>

namespace aow::gen {

// h.ay: {string resource id, card type}. Index = card id (0..43).
inline constexpr int kCardCount = 44;
inline constexpr std::array<std::array<int, 2>, kCardCount> kCardTable = {{
    {570360098, 0},
    {570360388, 1},
    {570360340, 0},
    {570360331, 0},
    {570360161, 0},
    {570360441, 1},
    {570360124, 1},
    {570360088, 1},
    {570360165, 0},
    {570360275, 2},
    {570360175, 0},
    {570360243, 2},
    {570360228, 2},
    {570360168, 1},
    {570360368, 1},
    {570360077, 0},
    {570360179, 0},
    {570360149, 1},
    {570360373, 2},
    {570360303, 2},
    {570360231, 0},
    {570360369, 1},
    {570360408, 2},
    {570360460, 2},
    {570360249, 0},
    {570360101, 2},
    {570360282, 1},
    {570360074, 2},
    {570360240, 0},
    {570360148, 1},
    {570360330, 1},
    {570360397, 2},
    {570360288, 0},
    {570360299, 2},
    {570360223, 2},
    {570360205, 2},
    {570360291, 1},
    {570360352, 0},
    {570360189, 0},
    {570360319, 1},
    {570360353, 2},
    {570360428, 1},
    {570360138, 3},
    {570360138, 3},
}};

// String id shared by the two wildcard cards (type 3).
inline constexpr int kWildcardStringId = 570360138;

}  // namespace aow::gen
