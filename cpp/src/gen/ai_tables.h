// gen/ai_tables.h — Mechanical translation of d.java (AI tables).
//
// d.java holds the per-continent AI data. The tables are translated
// verbatim; their semantics were mapped in Fase 2b (d.java + h.java):
//
//   * a = {37, 42, 48}: auto-resolve win percentages per difficulty E
//     (h.java:9147 j(): each round one side scores with probability
//     a[E]%). Difficulty E in {0,1,2}.
//   * b: per-continent phase lists (d.java:3-10). b[continent][phase] =
//     {targetContinent, slot, ...}: [0] is a continent index (the phase
//     the AI reinforces toward), the rest are slot indices 0..3 into the
//     d[continent][] territory lists. Used by d.f (first phase whose [0]
//     continent the AI owns a territory in) and d.c (reinforce-target
//     list: d[targetContinent][random slot] + front-line territories
//     in that continent, e.a(r) == 0 -- owned, in-continent, with an
//     enemy neighbour in the same continent).
//   * c: per-continent territory-name string ids (d.java:11-19).
//     c[continent][slot] (4 slots) lists the string ids of the AI's
//     priority territories in that continent; d.a(n) resolves them to
//     territory ids into d[continent][slot] (built by the engine from
//     the pack's string_entry values). Verified: all 22 ids resolve,
//     every slot's territories belong to its continent, and every
//     (targetContinent, slot) pair the b table can pick points at a
//     non-null d slot (no NPE reachable).
//   * d: computed table int[6][4][] allocated by d.a(n): same shape as
//     c (lengths only), filled by the engine. Not serialized.
#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace aow::gen {

// d.a: auto-resolve win % per difficulty E (0/1/2).
inline constexpr int kAutoResolveWinPct[3] = {37, 42, 48};

// d.b: per-continent AI phase lists (6 rows x 6 phases).
// b[continent][phase] = {targetContinent, slot, ...}: element [0] is a
// continent index; the remaining elements (if any) are slot indices
// 0..3 into d[targetContinent][]. Phase 0 has only [0] (no slot --
// d.c skips the route part when the phase is 0).
inline const std::array<std::array<std::vector<int>, 6>, 6> kAiWeights = {{
    {{{0}, {2, 0}, {1, 3}, {3, 0, 3}, {5, 1}, {4, 2}}},
    {{{1}, {0, 2}, {5, 1}, {3, 0}, {2, 2, 0}, {4, 2}}},
    {{{2}, {3, 3}, {0, 1}, {5, 0}, {4, 2}, {1, 3, 1}}},
    {{{3}, {5, 0}, {2, 2}, {1, 1}, {0, 2, 1}, {4, 2}}},
    {{{4}, {5, 3}, {2, 2}, {3, 1}, {1, 0}, {0, 2}}},
    {{{5}, {3, 1}, {4, 2}, {1, 0}, {2, 2}, {0, 2, 1}}},
}};

// d.c: per-continent AI priority-territory string ids (6 rows x 4 slots).
// -1 marks null (no territories for that cell). String ids are the full
// 0x22000000-style resource ids (e.g. 570360288); entry = id & 0x7FFF
// matches a territory's string_entry in map.json. d.a(n) resolves each
// cell to the territory ids, forming d[continent][slot] -- the lists
// d.d distributes continent bonuses over and d.c reinforces from.
inline constexpr int kAiStrings[6][4][3] = {
    {{-1, -1, -1}, {570360288, -1, -1}, {570360330, -1, -1}, {-1, -1, -1}},
    {{570360388, -1, -1}, {570360098, -1, -1}, {-1, -1, -1}, {570360408, -1, -1}},
    {{570360240, -1, -1}, {570360282, -1, -1}, {570360282, 570360240, -1}, {-1, -1, -1}},
    {{570360124, -1, -1}, {570360368, 570360303, -1}, {-1, -1, -1}, {570360373, 570360303, -1}},
    {{-1, -1, -1}, {-1, -1, -1}, {570360223, 570360299, -1}, {-1, -1, -1}},
    {{570360101, 570360369, 570360243}, {570360165, -1, -1}, {-1, -1, -1}, {570360074, 570360148, -1}},
};

// Lengths of each kAiStrings cell (d.a(n) allocates d[][][] with these
// lengths). Kept as a helper so the engine can allocate d the same way.
inline constexpr int kAiStringLengths[6][4] = {
    {0, 1, 1, 0}, {1, 1, 0, 1}, {1, 1, 2, 0},
    {1, 2, 0, 2}, {0, 0, 2, 0}, {3, 1, 0, 2},
};

}  // namespace aow::gen
