// input.h — Abstract input events (REWRITE-DESIGN.md §6, user decision
// 9 Dec 2026: the game is full touch).
//
// Cheat input MUST NOT be hardwired to keyboard codes. Every input
// arrives as an abstract InputEvent, and the cheat detector (q.c) is fed
// ONLY by CheatKey events carrying raw Glu mask bits — the same masks as
// in data/cheats.json. Producers of events:
//   * the SDL shell: pointer (mouse/touch) -> PointerDown/Move/Up;
//     the on-screen cheat keypad buttons -> CheatKey;
//     the on-screen cheat toggle button -> CheatModeToggle.
//   * a future Android shell: touch -> the same events.
//   * tests: synthetic events, no window needed.
// Consumers never see SDL keycodes or raw mouse state — only these
// events. In particular there is NO keyboard path to the cheat detector
// anywhere in the codebase (grep for SDLK_1..SDLK_5: nothing).
//
// The shape mirrors the original: canvas k delivered
// pointerPressed/Dragged/Released -> h.z/B/A, and the key mask h.cw was
// polled per tick -> q.c(). The rewrite keeps the same two channels;
// only the physical source changed (touch keypad instead of phone keys).
// A keypad tap fires on press-down (pointerPressed), matching q.c()'s
// per-tick poll of a key that is down.
#pragma once
#include <string>
#include <vector>

#include "game_data.h"
#include "gen/cheat_detector.h"

namespace aow {

class MapView;  // render/map_view.h (the router hit-tests against the view)

enum class InputEventKind {
    PointerDown,      // x, y (screen px) — k.pointerPressed -> h.z
    PointerMove,      // x, y — k.pointerDragged -> h.B
    PointerUp,        // x, y — k.pointerReleased -> h.A
    CheatKey,         // mask: one raw Glu key-state mask bit (cheats.json)
    CheatModeToggle,  // flip cheat-input mode on/off (toggle button only)
};

struct InputEvent {
    InputEventKind kind;
    int x = 0, y = 0;   // screen px (pointer events; tap position otherwise)
    int mask = 0;       // CheatKey only: raw Glu mask bit
};

// One keypad button = one raw mask bit. Built from the loaded cheats
// (data/cheats.json, including mod overrides) by cheatKeysFromPack():
// distinct masks in first-appearance order, labelled K1..Kn.
struct CheatKeyDef {
    int mask = 0;
    std::string label;  // "K1", "K2", ...
};

// Distinct key masks used by the loaded cheats, in first-appearance
// order. For the base pack this is {131072, 16384, 2048, 524288,
// 262144} (K1..K5).
std::vector<CheatKeyDef> cheatKeysFromPack(const DataPack& pack);

// Human-readable effect name (for the log / status line).
const char* cheatEffectName(gen::CheatEffect effect);

// Cheat input handler: the ONLY consumer of CheatKey events. Owns the
// q.java detector (CheatDetector, built from the loaded cheats.json —
// see the note in gen/cheat_detector.h) and the cheat-mode flag.
//   * CheatModeToggle flips the mode; leaving the mode abandons a
//     half-entered sequence (matcher reset).
//   * CheatKey while the mode is OFF is IGNORED (keypad hidden; the
//     game plays normally). While ON it is fed to the detector.
//   * When a code fires, the fired cheat id is kept in
//     lastFiredCheatId() and the effect is returned; acting on it is
//     the shell's job — it forwards the id to GameEngine::fireCheat(id)
//     (Fase 2b), which applies the code's effect_spec. The handler also
//     records the rigged-dice flag, which the engine keeps in sync via
//     fireCheat.
class CheatInput {
  public:
    explicit CheatInput(const std::vector<Cheat>& cheats);
    CheatInput();  // base q.java table (tests / no data pack)

    bool cheatMode() const { return cheatMode_; }
    bool riggedDice() const { return riggedDice_; }
    // Cheat id of the code that fired on the last onEvent() call, or
    // -1 when the last event fired nothing.
    int lastFiredCheatId() const { return lastFiredCheatId_; }

    // Handles CheatKey / CheatModeToggle events; Pointer* events are
    // ignored. Returns the fired effect, if any.
    gen::CheatEffect onEvent(const InputEvent& ev, Logger& log);

  private:
    gen::CheatDetector detector_;
    std::vector<int> codeIds_;  // detector index -> cheat id (cheats.json)
    bool cheatMode_ = false;
    bool riggedDice_ = false;
    int lastFiredCheatId_ = -1;
};

// Routes a raw pointer press (screen coords) into exactly one event:
//   1. the cheat toggle button -> CheatModeToggle (the toggle button's
//      ONLY function — it does nothing else);
//   2. when cheat mode is ON, a keypad button -> CheatKey (its mask);
//   3. otherwise -> PointerDown (map interaction: select / pan).
// The router is the single place that decides what a tap means, so no
// shell ever interprets coordinates itself.
InputEvent routePointerDown(const MapView& view, int x, int y);

}  // namespace aow
