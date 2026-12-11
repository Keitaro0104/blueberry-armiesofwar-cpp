// shell_game.h — The playable shell driver for Armies of War.
//
// ShellGame owns the GameEngine and translates on-screen taps into
// engine actions. Every public method mirrors exactly one interaction
// the SDL shell offers (tap a territory, tap a card slot, press a
// button), so the headless scripted-play test drives the SAME code a
// finger uses — no parallel re-implementation of the rules.
//
// Tap policy (what one tap does):
//   * kDistribute: tap an owned territory -> +1 unit (a continent
//     bonus is placed first when one is pending for that territory's
//     continent; the engine enforces the order).
//   * kBattle: tap a valid source (>= 2 units, enemy neighbour) to
//     select it, tap an adjacent enemy territory to attack at once.
//     After a conquest, tap the conquered territory to move the
//     maximum allowed units in (1..min(source-1, 3)).
//   * kMove: tap a valid source, tap an adjacent owned territory to
//     move ALL movable units there.
//   * kExchange: tap card slots to select/deselect (max 3), TUKAR
//     trades the selected set, SELESAI confirms (the engine enforces
//     the mandatory-exchange gate: a 5-card hand must trade first).
// The phase-action button (SELESAI / AKHIRI SERANG / AKHIRI GILIRAN /
// SKIP) is phaseActionLabel(); it is hidden ("") when there is nothing
// to press (distribute auto-advances, game over, setup).
//
// Cheat input stays OUT of this class: the keypad feeds CheatInput
// (input.h), and the shell forwards the fired cheat id to
// GameEngine::fireCheat(id). No keyboard path to the detector exists
// anywhere (user decision 9 Dec 2026).
#pragma once
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "game_data.h"
#include "gen/game_engine.h"
#include "render/map_view.h"

namespace aow {

// Drives one game through the same tap actions the SDL shell offers.
// Every method mirrors one on-screen interaction, so the headless
// scripted-play test exercises exactly the code path a finger uses.
// (Card slots use LiveCardSlot from render/map_view.h — the view's
// exchange-panel type.)

class ShellGame {
  public:
    explicit ShellGame(const DataPack& pack, Logger* log = nullptr);

    // buildAiTables + newGame. Returns false + error on failure.
    bool startNewGame(const gen::GameConfig& cfg, std::string& error);

    // --- observable state (for the view / HUD) --------------------------
    const gen::GameEngine& engine() const { return engine_; }
    gen::GameEngine& engine() { return engine_; }
    int battleFrom() const { return battleFrom_; }
    int battleTo() const { return battleTo_; }
    const std::array<bool, 5>& selectedCards() const { return selectedCards_; }
    const std::string& lastMessage() const { return lastMessage_; }
    bool humanAlive() const;
    std::string phaseName() const;
    // "<ARMY>" for a player. (No leader name yet: the engine's
    // leaderId is the AI leader TYPE 0-2 from d.java, not a named
    // leader — and human players have -1. The named leader is chosen
    // at setup, which this shell does not have yet; see TODO.md.)
    std::string playerDisplayName(int player) const;
    // Objective text (rules.json win_objectives) for a player.
    std::string objectiveText(int player) const;
    // Hint line for the current phase (what to tap now).
    std::string phaseHint() const;
    // Last battle, human-readable ("DADU 6 5 4 VS 6 3 | -2/-1 TAKLUK!").
    // "" when no battle has happened yet.
    std::string lastBattleText() const;
    // Hand of the current player, resolved for the view.
    std::array<LiveCardSlot, 5> handView() const;
    // Phase-action button label ("" = hidden).
    std::string phaseActionLabel() const;
    // "<ARMY> | <FASE>" for the current player.
    std::string statusLine1() const;
    // "Pasukan: .. | Bonus benua: .. | Kartu: .. | Objektif: .."
    std::string statusLine3() const;

    // --- tap actions (return a HUD message; "" = no visible change) -----
    // Tap a territory on the map. Also drives selection/info.
    std::string tapTerritory(int territory);
    // Tap a card slot in the exchange panel (kExchange only).
    std::string tapCardSlot(int handSlot);
    // Trade the selected set (kExchange only).
    std::string pressTrade();
    // The phase-action button: SELESAI / AKHIRI SERANG / AKHIRI
    // GILIRAN on a human turn, SKIP on an AI turn.
    std::string pressPhaseAction();
    // The skip key (az()): human battle -> move, human move -> end
    // turn; AI turn -> jump to state 138 (q set) or fast-forward.
    std::string pressSkip();
    // Run the current AI turn. onStep is forwarded to runAiTurn (the
    // shell renders + pumps events there so the steps stay visible).
    void runAiTurn(
        const std::function<void(gen::GameEngine&, const std::string&)>& onStep = {});
    // Reset tap selection (battle source / card selection) — e.g.
    // after a phase change or a load.
    void clearSelection();

  private:
    // Selection is cleared automatically when the phase or the current
    // player changes (called at the top of every action method).
    void notePhaseChange();

    std::string tapDistribute(int territory);
    std::string tapBattle(int territory);
    std::string tapMove(int territory);
    bool hasEnemyNeighbour(int player, int territory) const;
    bool hasFriendlyNeighbour(int player, int territory) const;

    const DataPack& pack_;
    Logger* log_ = nullptr;
    gen::GameEngine engine_;
    int battleFrom_ = -1;
    int battleTo_ = -1;
    std::array<bool, 5> selectedCards_{};
    std::string lastMessage_;
    gen::Phase lastPhase_ = gen::Phase::kSetup;
    int lastPlayer_ = -1;
};

}  // namespace aow
