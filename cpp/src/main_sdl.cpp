// main_sdl.cpp — Interactive SDL2 front-end (Fase 2b: playable shell).
//
// Window 1280x720: the map schematic (map_view.cpp) rendered into a
// software Canvas, uploaded as an SDL texture each frame. The live
// GameEngine (ShellGame) drives the game; the MapView draws the engine
// state (owners, units, battle selection, exchange panel, action
// button). Logic tick 10 Hz (100 ms); render every frame (vsync when
// available). AI turns run ONE per tick via runAiTurn(onStep); each
// step renders and pumps events for a short delay so the steps stay
// visible and the window never freezes.
//
// INPUT (REWRITE-DESIGN.md §6, user decision 9 Dec 2026 — full touch):
// the shell translates raw SDL events into abstract InputEvents
// (src/input.h) and game taps (ShellGame), and nothing else. There is
// NO keyboard path to the cheat detector: keys 1-5 do nothing, and the
// only way to feed a cheat key is tapping a keypad button while cheat
// mode is ON. Pointer input follows the original's shape (canvas k:
// pointerPressed/Dragged/Released -> h.z/B/A).
//
// Tap order on pointer down (the regions never overlap):
//   1. phase-action button (SELESAI / AKHIRI SERANG / AKHIRI GILIRAN /
//      SKIP, bottom-right of the map area)
//   2. exchange panel: TUKAR button, card slots (kExchange only)
//   3. cheat toggle / keypad (routePointerDown — the single decider)
//   4. map (select / pan)
//
// Controls:
//   tap territory ............ game action for the current phase
//                              (distribute +1 / select source + attack /
//                              move / info in exchange phase)
//   tap card slot (exchange) . select/deselect a card (max 3)
//   TUKAR button ............. trade the selected set
//   phase-action button ...... SELESAI (exchange) / AKHIRI SERANG
//                              (battle) / AKHIRI GILIRAN (move) /
//                              SKIP (AI turn: jump to state 138 when
//                              cheat 0 is ON, else fast-forward)
//   hover / left-click ....... select a territory (info in the bottom
//                              panel); right-click deselects
//   mouse wheel .............. zoom at the pointer (shell convenience;
//                              the original has no wheel)
//   left-drag ................ pan the map
//   F ........................ fit the map to the window
//   F5 / F9 .................. save / load game (aow_save.bin)
//   R ........................ new game (same config, fresh seed)
//   S ........................ skip key (pressSkipKey)
//   Esc / Q .................. quit
//   CHEAT button (top-right) . toggle cheat-input mode on/off; while
//                              ON, the keypad panel appears and its
//                              buttons send cheat keys (K1..K5) to the
//                              detector; the shell forwards the fired
//                              cheat id to GameEngine::fireCheat, so
//                              the effects REALLY run (Fase 2b).
//
// Usage: aow_sdl [--datapack DIR] [--mods DIR] [--players N]
//                [--humans N] [--difficulty N] [--seed N]
//   --seed 0 (default) = time-based seed; any other value replays the
//   same game.
#include <SDL.h>

#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "app_init.h"
#include "gen/game_engine.h"
#include "input.h"
#include "render/canvas.h"
#include "render/map_view.h"
#include "shell_game.h"

using namespace aow;

namespace {

// Set by the SIGINT/SIGTERM handler so the loop exits cleanly and the
// log is printed (also lets `timeout` end a dummy-driver run tidy).
volatile std::sig_atomic_t g_stopRequested = 0;
void onSignal(int) { g_stopRequested = 1; }

uint64_t timeSeed() {
    return static_cast<uint64_t>(std::time(nullptr)) * 1099511628211ULL +
           1469598103934665603ULL;
}

std::string trunc100(const std::string& s) {
    return s.size() <= 150 ? s : s.substr(0, 149) + ".";
}

}  // namespace

int main(int argc, char** argv) {
    std::string datapack = "../../data";
    std::string modsDir = "../mods";
    int players = 3, humans = 1, difficulty = 0;
    uint64_t seedArg = 0;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto nextInt = [&](const char* flag) -> int {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << flag << "\n";
                std::exit(2);
            }
            return std::atoi(argv[++i]);
        };
        if (a == "--datapack" && i + 1 < argc) datapack = argv[++i];
        else if (a == "--mods" && i + 1 < argc) modsDir = argv[++i];
        else if (a == "--players") players = nextInt("--players");
        else if (a == "--humans") humans = nextInt("--humans");
        else if (a == "--difficulty") difficulty = nextInt("--difficulty");
        else if (a == "--seed") seedArg = static_cast<uint64_t>(std::atoll(argv[++i]));
        else if (a == "--help") {
            std::cout << "Usage: aow_sdl [--datapack DIR] [--mods DIR] "
                         "[--players N] [--humans N] [--difficulty N] "
                         "[--seed N]\n";
            return 0;
        } else {
            std::cerr << "unknown argument: " << a << "\n";
            return 2;
        }
    }
    if (players < 2 || players > 6) {
        std::cerr << "players must be 2..6\n";
        return 2;
    }
    if (humans < 1 || humans > players) {
        std::cerr << "humans must be 1..players\n";
        return 2;
    }
    if (difficulty < 0 || difficulty > 2) {
        std::cerr << "difficulty must be 0..2\n";
        return 2;
    }

    Logger log;
    log.info("aow_sdl — Armies of War Fase 2b (playable shell)");
    AppInit app;
    if (!initApp(datapack, modsDir, app, log)) {
        log.print();
        return 1;
    }

    // Cheat input: abstract events only (input.h). The keypad buttons
    // are built from the loaded cheats.json — K1..K5 for the base pack.
    CheatInput cheat(app.pack.cheats);
    std::vector<CheatKeyDef> cheatKeys = cheatKeysFromPack(app.pack);
    log.info("cheat input: event abstrak (tanpa keyboard); keypad buttons:");
    for (const auto& k : cheatKeys) {
        log.info("  " + k.label + " = mask " + std::to_string(k.mask));
    }

    // The live game: engine + tap driver (ShellGame). Default config =
    // the verified simulation setup (3 players, 1 human) at difficulty
    // 0; --seed replays the same game, otherwise the seed is time-based.
    ShellGame shell(app.pack, &log);
    gen::GameConfig cfg;
    cfg.players = players;
    cfg.humans = humans;
    cfg.difficulty = difficulty;
    cfg.seed = (seedArg != 0) ? seedArg : timeSeed();
    {
        std::string err;
        if (!shell.startNewGame(cfg, err)) {
            log.error("newGame failed: " + err);
            log.print();
            return 1;
        }
    }
    log.info("new game: " + shell.lastMessage());
    const std::string savePath = "aow_save.bin";

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        log.error(std::string("SDL_Init failed: ") + SDL_GetError());
        log.print();
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow(
        "Armies of War — C++ rewrite (Fase 2b, playable)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_SHOWN);
    if (!window) {
        log.error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        SDL_Quit();
        log.print();
        return 1;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        log.warn(std::string("accelerated renderer unavailable, using software: ") +
                 SDL_GetError());
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        log.error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        log.print();
        return 1;
    }
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STREAMING, 1280, 720);
    if (!texture) {
        log.error(std::string("SDL_CreateTexture failed: ") + SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        log.print();
        return 1;
    }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    Canvas canvas(1280, 720);
    MapView view(app.pack, 1280, 720, log);
    view.setCheatKeys(cheatKeys);
    std::string hudMessage = shell.lastMessage();
    uint64_t tickCount = 0;
    uint32_t lastTickMs = SDL_GetTicks();
    bool running = true;
    bool dragging = false;
    int dragStartX = 0, dragStartY = 0;
    bool dragMoved = false;
    bool gameOverLogged = false;

    // Push the engine state into the view every frame.
    auto syncView = [&]() {
        LiveViewState s;
        const auto& eng = shell.engine();
        s.state = &eng.state();
        s.playerArmySlots = eng.state().armySlotPerPlayer;
        s.currentPlayer = eng.currentPlayer();
        s.phase = eng.phase();
        s.currentPlayerIsAI = eng.isCurrentPlayerAI();
        s.battleFrom = shell.battleFrom();
        s.battleTo = shell.battleTo();
        s.pendingOccupation = eng.pendingOccupation();
        s.hand = shell.handView();
        s.selectedCards = shell.selectedCards();
        s.phaseActionLabel = shell.phaseActionLabel();
        s.phaseHint = shell.phaseHint();
        s.battleText = shell.lastBattleText();
        s.statusLine1 = shell.statusLine1();
        s.statusLine3 = shell.statusLine3();
        view.setLiveState(s);
    };

    auto renderFrame = [&]() {
        syncView();
        view.render(canvas);
        // Status overlay: tick + round + cheat flags.
        std::string status = "TICK " + std::to_string(tickCount) +
                             "  |  RONDE " + std::to_string(shell.engine().turnCount()) +
                             "  |  CHEAT: " + (cheat.cheatMode() ? "ON" : "OFF") +
                             "  |  Q:" + (shell.engine().flagQ() ? "ON" : "OFF") +
                             "  |  DADU:" +
                             (shell.engine().riggedDice() ? "CURANG" : "NORMAL") +
                             (shell.engine().fastForward() ? "  |  FF" : "");
        canvas.drawText(status, 12, 10, 1, rgb(0xECF0F1));
        if (!hudMessage.empty())
            canvas.drawText(trunc100(hudMessage), 12, 24, 1, rgb(0xF1C40F));
        SDL_UpdateTexture(texture, nullptr, canvas.pixels(), 1280 * 4);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
    };

    // A keypad sequence fired (id >= 0): forward it to the engine so
    // the effect REALLY runs (Fase 2b) instead of only logging.
    auto forwardFiredCheat = [&]() {
        int id = cheat.lastFiredCheatId();
        if (id < 0) return;
        shell.engine().fireCheat(id);
        hudMessage = "Cheat " + std::to_string(id) + " menyala";
        log.info(hudMessage);
    };

    // One pointer press: game buttons first, then the cheat router,
    // then the map. Returns true when the press starts a map drag.
    auto pointerDown = [&](int x, int y) -> bool {
        if (view.phaseActionHit(x, y)) {
            hudMessage = shell.pressPhaseAction();
            if (!hudMessage.empty()) log.info(hudMessage);
            return false;
        }
        int slot = view.cardSlotHit(x, y);
        if (slot >= 0) {
            hudMessage = shell.tapCardSlot(slot);
            if (!hudMessage.empty()) log.info(hudMessage);
            return false;
        }
        if (view.tradeButtonHit(x, y)) {
            hudMessage = shell.pressTrade();
            if (!hudMessage.empty()) log.info(hudMessage);
            return false;
        }
        InputEvent in = routePointerDown(view, x, y);
        if (in.kind == InputEventKind::CheatModeToggle) {
            cheat.onEvent(in, log);
            view.setCheatMode(cheat.cheatMode());
        } else if (in.kind == InputEventKind::CheatKey) {
            cheat.onEvent(in, log);
            forwardFiredCheat();
        } else {
            return true;  // PointerDown: map interaction starts here.
        }
        return false;
    };

    auto saveGame = [&]() {
        std::vector<uint8_t> bytes;
        std::string err;
        if (!shell.engine().save(bytes, err)) {
            hudMessage = "Simpan gagal: " + err;
            return;
        }
        std::ofstream out(savePath, std::ios::binary);
        if (!out) {
            hudMessage = "Simpan gagal: tidak bisa tulis " + savePath;
            return;
        }
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        hudMessage = "Tersimpan: " + savePath + " (" +
                     std::to_string(bytes.size()) + " byte)";
        log.info(hudMessage);
    };

    auto loadGame = [&]() {
        std::ifstream in(savePath, std::ios::binary);
        if (!in) {
            hudMessage = "Muat gagal: tidak ada " + savePath;
            return;
        }
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
        std::string err;
        if (!shell.engine().load(bytes, err)) {
            hudMessage = "Muat gagal: " + err;
            return;
        }
        shell.clearSelection();
        gameOverLogged = false;
        hudMessage = "Save dimuat (" + std::to_string(bytes.size()) + " byte)";
        log.info(hudMessage);
    };

    auto restartGame = [&]() {
        gen::GameConfig cfg2 = cfg;
        if (seedArg == 0) cfg2.seed = timeSeed();
        std::string err;
        if (!shell.startNewGame(cfg2, err)) {
            hudMessage = "Game baru gagal: " + err;
            return;
        }
        gameOverLogged = false;
        hudMessage = shell.lastMessage();
        log.info(hudMessage);
    };

    // One AI sub-step (runAiTurn's onStep): render the step, then pump
    // events for a short delay so the user can watch and intervene
    // (SKIP / cheat keypad / quit). The delay is short when the AI
    // turn is fast-forwarded or the human is already eliminated.
    auto aiStep = [&](gen::GameEngine&, const std::string&) {
        renderFrame();
        int delayMs = (shell.engine().fastForward() || !shell.humanAlive()) ? 40 : 300;
        uint32_t until = SDL_GetTicks() + static_cast<uint32_t>(delayMs);
        while (running && !g_stopRequested && SDL_GetTicks() < until) {
            SDL_Event ev;
            if (!SDL_WaitEventTimeout(&ev, 10)) continue;
            if (ev.type == SDL_QUIT) {
                running = false;
                break;
            }
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_ESCAPE || key == SDLK_q) {
                    running = false;
                    break;
                }
                continue;  // other keys ignored during AI steps
            }
            if (ev.type == SDL_MOUSEBUTTONDOWN &&
                ev.button.button == SDL_BUTTON_LEFT) {
                // Buttons only: SKIP / cheat UI. Map taps are ignored
                // while the AI is playing.
                if (view.phaseActionHit(ev.button.x, ev.button.y)) {
                    hudMessage = shell.pressPhaseAction();
                    if (!hudMessage.empty()) log.info(hudMessage);
                    renderFrame();
                } else {
                    InputEvent in = routePointerDown(view, ev.button.x, ev.button.y);
                    if (in.kind == InputEventKind::CheatModeToggle) {
                        cheat.onEvent(in, log);
                        view.setCheatMode(cheat.cheatMode());
                        renderFrame();
                    } else if (in.kind == InputEventKind::CheatKey) {
                        cheat.onEvent(in, log);
                        forwardFiredCheat();
                        renderFrame();
                    }
                }
            }
        }
    };

    log.info("SDL window open (1280x720). Tick 10 Hz, render per frame.");
    while (running && !g_stopRequested) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_MOUSEMOTION: {
                    // PointerMove event (k.pointerDragged -> h.B).
                    int picked = view.pick(ev.motion.x, ev.motion.y);
                    view.hover(picked);
                    if (dragging) {
                        int dx = ev.motion.x - dragStartX;
                        int dy = ev.motion.y - dragStartY;
                        if (std::abs(dx) + std::abs(dy) > 4) dragMoved = true;
                        if (dragMoved) {
                            view.pan(dx, dy);
                            dragStartX = ev.motion.x;
                            dragStartY = ev.motion.y;
                        }
                    }
                    break;
                }
                case SDL_MOUSEBUTTONDOWN:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        // One tap = one action (button / keypad / map).
                        if (pointerDown(ev.button.x, ev.button.y)) {
                            dragging = true;
                            dragMoved = false;
                            dragStartX = ev.button.x;
                            dragStartY = ev.button.y;
                        }
                    } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                        view.select(-1);
                    }
                    break;
                case SDL_MOUSEBUTTONUP:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        // Only a press that started on the map can end
                        // in a tap-select (a press consumed by a button
                        // must never select a territory on release).
                        bool wasMapPress = dragging;
                        dragging = false;
                        if (wasMapPress && !dragMoved) {
                            // PointerUp without a drag = tap = game action.
                            int picked = view.pick(ev.button.x, ev.button.y);
                            view.select(picked);
                            if (picked >= 0) {
                                std::string msg = shell.tapTerritory(picked);
                                if (!msg.empty()) {
                                    hudMessage = msg;
                                    log.info(msg);
                                }
                            }
                        }
                    }
                    break;
                case SDL_MOUSEWHEEL:
                    view.zoomAt(ev.wheel.mouseX, ev.wheel.mouseY,
                                ev.wheel.y > 0 ? 1.15 : 1.0 / 1.15);
                    break;
                case SDL_KEYDOWN: {
                    if (ev.key.repeat) break;
                    SDL_Keycode key = ev.key.keysym.sym;
                    if (key == SDLK_ESCAPE || key == SDLK_q) {
                        running = false;
                    } else if (key == SDLK_f) {
                        view.fitView();
                        log.info("view fitted");
                    } else if (key == SDLK_F5) {
                        saveGame();
                    } else if (key == SDLK_F9) {
                        loadGame();
                    } else if (key == SDLK_r) {
                        restartGame();
                    } else if (key == SDLK_s) {
                        hudMessage = shell.pressSkip();
                        if (!hudMessage.empty()) log.info(hudMessage);
                    }
                    // NOTE: no keyboard cheat path by design (user
                    // decision 9 Dec 2026). Keys 1-5 deliberately do
                    // nothing — cheat keys come only from the keypad.
                    break;
                }
            }
        }

        // Logic tick at 10 Hz (100 ms), like the original's main loop.
        // One AI turn per tick at most (no catch-up bursts: a turn
        // already takes ~1.5 s of stepped delays inside runAiTurn).
        uint32_t now = SDL_GetTicks();
        if (now - lastTickMs >= 100) {
            lastTickMs = now;
            ++tickCount;
            if (shell.engine().isCurrentPlayerAI() &&
                !shell.engine().isGameOver()) {
                shell.runAiTurn(aiStep);
            }
        }

        if (shell.engine().isGameOver() && !gameOverLogged) {
            gameOverLogged = true;
            int w = shell.engine().winner();
            hudMessage = w >= 0 ? "GAME OVER - pemenang: " + shell.playerDisplayName(w)
                                : "GAME OVER";
            log.info(hudMessage);
        }

        // Render every frame.
        renderFrame();
        SDL_Delay(1);
    }

    log.info("SDL window closed after " + std::to_string(tickCount) + " ticks");
    log.print();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
