// render/map_view.h — The Risk-map scene (foundation render).
//
// What this draws, honestly: a SCHEMATIC of the verified map data —
// territory dots at the widget positions (119.glu), adjacency lines,
// troop badges at the badge positions (185.glu, mapped into map space
// with the inverse of the least-squares fit from MAP-DATA-FINDINGS.md
// §6: widget = (badge - offset) / scale; residual up to ~9 px in map
// space, ~4 px on screen at fit scale), map markers (187.glu) as dots,
// and the 6 leader portraits from the data pack. It is NOT the original
// map artwork: the original map is assembled from sprite fN frames
// (Glu sprite system, not decoded yet — Fase 2b), and the 640x360 PNGs
// in the pack are title art, not the map. The schematic is the truthful
// render of what Fase 0 verified.
//
// Layout (canvas 1280x720 default): map area y 0..600, bottom panel
// y 600..720 with the selected territory's info (left) and the 6 leader
// portraits + names (right).
//
// Picking: nearest territory widget within 28/scale px of the pointer
// (mirrors o.a()'s hit test, which walks the widget list back to front).
// The original map wraps horizontally (o.a(): x += g / -= g); the
// schematic does not wrap — noted in TODO.md.
//
// Cheat UI (REWRITE-DESIGN.md §6, user decision 9 Dec 2026): one
// toggle button (top-right, "CHEAT") whose ONLY function is flipping
// cheat-input mode; when the mode is ON a keypad panel appears under it
// with one button per distinct mask (CheatKeyDef, built from
// data/cheats.json by cheatKeysFromPack()). The view does NOT own the
// mode — CheatInput does (input.h); the shell syncs the view after each
// toggle event. Hit-testing and drawing share the rect helpers below,
// so a button can never be drawn in one place and hit-tested in another.
#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "game_data.h"
#include "gen/game_engine.h"
#include "input.h"
#include "render/canvas.h"

namespace aow {

// Demo game state for the headless screenshots (main_headless renders
// map.png / map_cheat.png from it). The real initial setup lives in
// the engine (GameEngine::newGame, o.a — Fase 2b); the interactive
// shell draws the LIVE state instead (LiveViewState below).
struct DemoState {
    std::vector<int> owner;  // per territory: army slot (0..2)
    std::vector<int> units;  // per territory: unit count
    void buildDefault(const MapData& map, int players = 3, int unitsEach = 3);
};

struct ViewTransform {
    double scale = 1.0;  // screen px per map px
    double offsetX = 0, offsetY = 0;  // screen = world * scale + offset
    void fit(int screenW, int screenH, int worldW, int worldH, int topPad,
             int bottomPad);
    std::pair<double, double> toScreen(double wx, double wy) const;
    std::pair<double, double> toWorld(double sx, double sy) const;
};

class MapView;  // (forward, for input.h)

// One card slot as the exchange panel shows it. Types 0/1/2 are the
// three suits (names untraced in the decompile — shown as T0/T1/T2);
// type 3 is the wildcard.
struct LiveCardSlot {
    int row = -1;        // deck row, -1 = empty slot
    int type = -1;       // 0/1/2 suits, 3 = wildcard
    int territory = -1;  // territory id, -1 = wildcard
};

// Live game state for the view, pushed every frame by the shell.
// state == nullptr means the demo schematic (headless screenshots).
// Layout note: the exchange panel + action button assume the 1280x720
// shell window (the only place live state is ever set).
struct LiveViewState {
    const gen::GameState* state = nullptr;
    std::vector<int> playerArmySlots;  // player -> army slot
    int currentPlayer = 0;
    gen::Phase phase = gen::Phase::kSetup;
    bool currentPlayerIsAI = false;
    int battleFrom = -1, battleTo = -1;
    bool pendingOccupation = false;
    std::array<LiveCardSlot, 5> hand{};
    std::array<bool, 5> selectedCards{};
    std::string phaseActionLabel;  // "" = hidden
    std::string phaseHint;
    std::string battleText;
    std::string statusLine1;  // "<ARMY> - <LEADER> | <FASE>"
    std::string statusLine3;  // "Pasukan: .. | Kartu: .. | Objektif: .."
};

class MapView {
   public:
    MapView(const DataPack& pack, int screenW, int screenH, Logger& log);

    void render(Canvas& canvas);
    // Picking: nearest territory to a screen point (returns -1 if none).
    int pick(double screenX, double screenY) const;
    void select(int territoryId) { selected_ = territoryId; }
    void hover(int territoryId) { hovered_ = territoryId; }
    int selected() const { return selected_; }
    int hovered() const { return hovered_; }
    void zoomAt(double screenX, double screenY, double factor);
    void pan(double dx, double dy);
    void fitView();

    // --- Cheat UI (see the header note above) ---
    struct Rect {
        int x = 0, y = 0, w = 0, h = 0;
        bool contains(int px, int py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };
    void setCheatKeys(std::vector<CheatKeyDef> keys) { cheatKeys_ = std::move(keys); }
    void setCheatMode(bool on) { cheatMode_ = on; }
    bool cheatMode() const { return cheatMode_; }
    Rect cheatToggleRect() const;
    Rect cheatKeyRect(int index) const;
    bool cheatToggleHit(int x, int y) const { return cheatToggleRect().contains(x, y); }
    // Key index (0..n-1) or -1. Returns -1 while cheat mode is OFF.
    int cheatKeyHit(int x, int y) const;
    int cheatKeyMask(int index) const;
    int cheatKeyCount() const { return static_cast<int>(cheatKeys_.size()); }

    // Badge-space (185.glu, 416x191) -> map space (2608x1121), via the
    // inverse least-squares fit (findings §6). Residual up to ~9 px.
    static std::pair<double, double> badgeToWorld(int badgeX, int badgeY);

    const DemoState& demo() const { return demo_; }
    DemoState& demo() { return demo_; }
    const ViewTransform& view() const { return view_; }

    // --- Live game state (SDL shell; set every frame) -------------------
    // state == nullptr means the demo schematic (headless screenshots).
    void setLiveState(const LiveViewState& s) { live_ = s; }
    const LiveViewState& liveState() const { return live_; }
    // Phase-action button (SELESAI / AKHIRI SERANG / AKHIRI GILIRAN /
    // SKIP) in the map area, bottom-right. Empty rect when hidden.
    Rect phaseActionRect() const;
    bool phaseActionHit(int x, int y) const {
        return phaseActionRect().contains(x, y);
    }
    // Exchange panel (only while live && phase == kExchange).
    Rect tradeButtonRect() const;
    bool tradeButtonHit(int x, int y) const {
        return tradeButtonRect().contains(x, y);
    }
    Rect cardSlotRect(int index) const;
    // Card slot index (0..4) or -1.
    int cardSlotHit(int x, int y) const;

   private:
    const DataPack& pack_;
    int screenW_, screenH_;
    ViewTransform view_;
    DemoState demo_;
    LiveViewState live_;
    int selected_ = -1;
    int hovered_ = -1;
    std::vector<Image> portraits_;  // 6 leader portraits (may be empty)
    std::vector<bool> portraitOk_;
    bool portraitsLoaded_ = false;
    // Cheat UI state (owned by CheatInput; mirrored here for drawing).
    bool cheatMode_ = false;
    std::vector<CheatKeyDef> cheatKeys_;

    void loadPortraits(Logger& log);
    void drawMapArea(Canvas& c);
    void drawBottomPanel(Canvas& c);
    void drawCheatUI(Canvas& c);
    void drawActionButton(Canvas& c);
    void drawExchangePanel(Canvas& c);
    Rgba continentColor(int continent) const;
};

}  // namespace aow
