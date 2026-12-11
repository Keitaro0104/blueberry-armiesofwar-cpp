// gen/cheat_detector.h — Mechanical translation of q.java.
//
// q.java is the hidden cheat-code detector: 3 key sequences of Glu
// key-state mask bits. Polling (q.c()) runs once per logic tick with the
// current key mask (h.cw):
//   * each code has a "still possible" flag (b[]); a code drops out the
//     moment the pressed key does not match its next expected key
//     (h.O(mask) tests (cw & mask) != 0 — see note below);
//   * when any code matches at the current position, the match position
//     (d) advances; when a code completes, its effect fires (q.a(code))
//     and the matcher resets (d()).
// Effects (q.a, verbatim):
//   code 0 (keys 131072, 16384, 2048): toggle h.q (static boolean flag).
//     The only verified runtime use of h.q is h.java:5444 (key handler):
//     q=true -> F=false and state 138; q=false -> fast-forward the AI
//     turn (v=true, widgets reset — NOT quit-to-menu, NOT save; corrected
//     2026-12-10). Full trace in data/cheats.json (VERIFIED).
//   code 1 (keys 524288, 262144, 131072): deal 5 cards to the current
//     player (h.o(h.ad) x5), then disarm (one-shot). VERIFIED.
//   code 2 (keys 16384, 16384, 16384): toggle rigged dice — ON: h.M()
//     sets gg=true (attacker dice always 6, defender 0-4, never 6);
//     OFF: h.O() sets gg=false. VERIFIED.
//
// NOTE on h.O(int): it is overloaded in h.java — O(int mask) tests a key
// mask, O() (no args) un-rigs the dice. They are different functions
// sharing a name; here they are keyMaskMatches() and unrigDice().
//
// INPUT (user decision 9 Dec 2026, REWRITE-DESIGN.md §6): the game is
// full touch, so NOTHING feeds this detector from a keyboard. The only
// feed is abstract CheatKey events (src/input.h) carrying raw mask bits
// — the same masks as in data/cheats.json — produced by the on-screen
// cheat keypad. The detector itself does not know or care what produced
// the mask; a key press is a key press, whether it came from a phone key
// (original) or a touch button (rewrite).
//
// DATA-DRIVEN SEQUENCES: the default table below is the verified q.java
// table. The engine builds the detector from data/cheats.json instead
// (CheatDetector(sequences)), so a mod can add its own cheat codes.
// Two deliberate deviations from q.java, both behavior-identical for
// the base codes (all length 3):
//   * per-code match positions instead of q.java's single shared d.
//     With equal-length sequences every surviving code has matched the
//     same number of polls, so its position always equals the shared
//     counter; the per-code form only matters for a mod-added code of a
//     different length, where the shared counter would be wrong.
//   * pollCode() reports the fired code's index; poll() maps indices
//     0-2 to the q.java effects. A mod-added code (index 3+) returns
//     None from poll(); the caller reads the id via pollCode() and
//     forwards it to GameEngine::fireCheat(id), which applies the
//     code's effect_spec from cheats.json (Fase 2b).
#pragma once
#include <cstddef>
#include <vector>

namespace aow::gen {

enum class CheatEffect {
    None,
    ToggleFlagQ,     // code 0: h.q = !h.q
    DealFiveCards,   // code 1: h.o(currentPlayer) x5 (one-shot)
    RiggedDiceOn,    // code 2, arming: h.M()
    RiggedDiceOff,   // code 2, disarming: h.O()
};

struct CheatCode {
    std::vector<int> keys;  // raw Glu key-state mask bits, in order
    int id = -1;            // 0, 1, 2 (index into the table)
};

// The three sequences (q.a, verbatim). Default table for the
// no-argument constructor; the engine uses data/cheats.json instead.
inline const std::vector<std::vector<int>> kCheatSequences = {
    {131072, 16384, 2048},
    {524288, 262144, 131072},
    {16384, 16384, 16384},
};

class CheatDetector {
   public:
    CheatDetector();  // q.java table (kCheatSequences)
    explicit CheatDetector(std::vector<std::vector<int>> sequences);

    // q.a(): (re)initialise — all codes possible, positions 0, toggles off.
    void reset();
    // q.d(): reset the matcher only (b[] = true, positions = 0). The
    // toggle states (c[]) are NOT cleared here — that is the original's
    // exact behavior; clearing them would desync the rigged-dice state.
    void resetMatcher();
    // q.c(): poll once with the current key mask (h.cw in the original;
    // a CheatKey event's mask in the rewrite). Returns the effect that
    // fired, if any (codes 0-2 only; see the header note).
    CheatEffect poll(int keyMask);
    // Same poll, but returns the fired code's index in the sequence
    // table (or -1). The caller maps the index to a cheat id.
    int pollCode(int keyMask);
    // q.a(code): the toggle state of each code (c[]). Code 1 is one-shot
    // (auto-disarms after firing); codes 0 and 2 stay armed until their
    // sequence is entered again.
    bool armed(int code) const;
    size_t codeCount() const { return sequences_.size(); }

   private:
    std::vector<std::vector<int>> sequences_;
    std::vector<bool> possible_;  // q.b[]
    std::vector<bool> toggled_;   // q.c[]
    std::vector<int> positions_;  // per-code q.d (see the header note)
};

}  // namespace aow::gen
