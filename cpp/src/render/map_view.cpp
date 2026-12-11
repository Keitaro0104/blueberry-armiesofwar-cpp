// render/map_view.cpp — Schematic Risk-map scene. See map_view.h.
#include "render/map_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace aow {

void DemoState::buildDefault(const MapData& map, int players, int unitsEach) {
    owner.assign(map.territories.size(), -1);
    units.assign(map.territories.size(), unitsEach);
    for (size_t i = 0; i < map.territories.size(); ++i) {
        owner[i] = static_cast<int>(i % static_cast<size_t>(players));
    }
}

void ViewTransform::fit(int screenW, int screenH, int worldW, int worldH, int topPad,
                        int bottomPad) {
    int availH = screenH - topPad - bottomPad;
    scale = std::min(static_cast<double>(screenW) / worldW,
                     static_cast<double>(availH) / worldH);
    offsetX = (screenW - worldW * scale) / 2.0;
    offsetY = topPad + (availH - worldH * scale) / 2.0;
}

std::pair<double, double> ViewTransform::toScreen(double wx, double wy) const {
    return {wx * scale + offsetX, wy * scale + offsetY};
}

std::pair<double, double> ViewTransform::toWorld(double sx, double sy) const {
    return {(sx - offsetX) / scale, (sy - offsetY) / scale};
}

std::pair<double, double> MapView::badgeToWorld(int badgeX, int badgeY) {
    // Inverse of findings §6: badge_x = 0.1931*l + 25.4,
    // badge_y = 0.2983*m - 46.6.
    return {(badgeX - 25.4) / 0.1931, (badgeY + 46.6) / 0.2983};
}

MapView::MapView(const DataPack& pack, int screenW, int screenH, Logger& log)
    : pack_(pack), screenW_(screenW), screenH_(screenH) {
    demo_.buildDefault(pack.map, pack.rules.defaultPlayers, 3);
    fitView();
    loadPortraits(log);
}

void MapView::fitView() {
    view_.fit(screenW_, screenH_, pack_.map.width, pack_.map.height, 8, 128);
}

void MapView::zoomAt(double screenX, double screenY, double factor) {
    auto before = view_.toWorld(screenX, screenY);
    view_.scale = std::max(0.05, std::min(4.0, view_.scale * factor));
    auto after = view_.toWorld(screenX, screenY);
    view_.offsetX += (after.first - before.first) * view_.scale;
    view_.offsetY += (after.second - before.second) * view_.scale;
}

void MapView::pan(double dx, double dy) {
    view_.offsetX += dx;
    view_.offsetY += dy;
}

int MapView::pick(double screenX, double screenY) const {
    auto world = view_.toWorld(screenX, screenY);
    double best = 28.0 / view_.scale;  // pick radius in map px
    int bestId = -1;
    // Walk back to front like o.a() (last widget wins on overlap).
    for (int i = static_cast<int>(pack_.map.territories.size()) - 1; i >= 0; --i) {
        const auto& t = pack_.map.territories[static_cast<size_t>(i)];
        double dx = t.posX - world.first;
        double dy = t.posY - world.second;
        double d = std::sqrt(dx * dx + dy * dy);
        if (d <= best) {
            best = d;
            bestId = i;
        }
    }
    return bestId;
}

Rgba MapView::continentColor(int continent) const {
    // Schematic palette (NOT the original's colors — the original map
    // colors live in the undecoded sprite system). One hue per continent.
    switch (continent) {
        case 0: return rgb(0x2ECC71);  // South America — green
        case 1: return rgb(0x3498DB);  // North America — blue
        case 2: return rgb(0xE67E22);  // Africa — orange
        case 3: return rgb(0x9B59B6);  // Europe — purple
        case 4: return rgb(0x1ABC9C);  // Oceania — teal
        case 5: return rgb(0xE74C3C);  // Asia — red
        default: return rgb(0x95A5A6);
    }
}

void MapView::loadPortraits(Logger& log) {
    if (portraitsLoaded_) return;
    portraitsLoaded_ = true;
    portraits_.resize(pack_.leaders.size());
    portraitOk_.assign(pack_.leaders.size(), false);
    for (size_t i = 0; i < pack_.leaders.size(); ++i) {
        const auto& leader = pack_.leaders[i];
        std::string path = pack_.dataDir + "/" + leader.portraitFile;
        std::string err;
        if (portraits_[i].loadPng(path, err)) {
            portraitOk_[i] = true;
        } else {
            log.warn("map view: cannot load portrait " + path + " (" + err + ")");
        }
    }
}

void MapView::drawMapArea(Canvas& c) {
    // Ocean background.
    c.fillRect(0, 0, screenW_, 600, rgb(0x0B1526));

    // Adjacency lines (faint).
    Rgba lineColor{0x3A, 0x4A, 0x63, 255};
    for (const auto& t : pack_.map.territories) {
        auto a = view_.toScreen(t.posX, t.posY);
        for (int nb : t.neighbors) {
            if (nb <= t.id) continue;  // each edge once
            const auto& b = pack_.map.territories[static_cast<size_t>(nb)];
            auto bp = view_.toScreen(b.posX, b.posY);
            c.drawLine(static_cast<int>(a.first), static_cast<int>(a.second),
                       static_cast<int>(bp.first), static_cast<int>(bp.second), lineColor);
        }
    }

    // Map markers (187.glu) as small amber dots.
    for (const auto& m : pack_.map.markers) {
        auto p = view_.toScreen(m.x, m.y);
        c.fillCircle(static_cast<int>(p.first), static_cast<int>(p.second), 2,
                     rgb(0xF1C40F));
    }

    // Territory dots + badges.
    for (const auto& t : pack_.map.territories) {
        auto p = view_.toScreen(t.posX, t.posY);
        int cx = static_cast<int>(p.first), cy = static_cast<int>(p.second);
        // Live engine state when the shell set it; demo schematic
        // otherwise (headless screenshots). The engine's owner is a
        // PLAYER index — the badge color goes through that player's
        // army slot; the demo's owner already IS an army slot.
        int owner = -1, units = 0;
        int colorSlot = -1;
        if (live_.state) {
            const auto& ts = live_.state->territories[static_cast<size_t>(t.id)];
            owner = ts.owner;
            units = ts.units;
            if (owner >= 0 &&
                owner < static_cast<int>(live_.playerArmySlots.size()))
                colorSlot = live_.playerArmySlots[static_cast<size_t>(owner)];
        } else {
            owner = demo_.owner[static_cast<size_t>(t.id)];
            units = demo_.units[static_cast<size_t>(t.id)];
            colorSlot = owner;
        }
        uint32_t dark = 0, bright = 0;
        Rgba badgeFill = rgb(0x555555);
        if (colorSlot >= 0 && colorSlot < static_cast<int>(pack_.armies.size()) &&
            pack_.armyColor(colorSlot, dark, bright)) {
            badgeFill = rgb(bright);
        }
        // Dot in the continent color, ringed by the owner's army color.
        c.fillCircle(cx, cy, 8, continentColor(t.continent));
        c.drawCircle(cx, cy, 8, badgeFill);
        // Hover / selection rings.
        if (t.id == hovered_) c.drawCircle(cx, cy, 11, rgb(0xF1C40F));
        if (t.id == selected_) {
            c.drawCircle(cx, cy, 13, rgb(0xFFFFFF));
            c.drawCircle(cx, cy, 14, rgb(0xFFFFFF));
        }
        // Battle selection (live only): amber = attack/move source,
        // red = target / conquered territory awaiting occupation.
        if (live_.state) {
            if (t.id == live_.battleFrom) {
                c.drawCircle(cx, cy, 12, rgb(0xF39C12));
                c.drawCircle(cx, cy, 15, rgb(0xF39C12));
            }
            if (t.id == live_.battleTo) {
                c.drawCircle(cx, cy, 12, rgb(0xE74C3C));
                c.drawCircle(cx, cy, 15, rgb(0xE74C3C));
            }
        }
        // Troop badge at the badge-table position (mapped into map space).
        auto bw = badgeToWorld(t.badgeX, t.badgeY);
        auto bp = view_.toScreen(bw.first, bw.second);
        int bx = static_cast<int>(bp.first), by = static_cast<int>(bp.second);
        std::string count = std::to_string(units);
        int tw = c.textWidth(count, 1);
        int bwPx = tw + 6, bhPx = 11;
        c.fillRect(bx - bwPx / 2, by - bhPx / 2, bwPx, bhPx, badgeFill);
        c.drawRect(bx - bwPx / 2, by - bhPx / 2, bwPx, bhPx, rgb(0x111111));
        c.drawText(count, bx - tw / 2, by - 3, 1, rgb(0xFFFFFF));
    }
}

namespace {
// Truncate to at most n chars (the 3x5 font has no ellipsis glyph).
std::string trunc(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    return s.substr(0, n - 1) + ".";
}
}  // namespace

void MapView::drawBottomPanel(Canvas& c) {
    const int panelY = 600;
    c.fillRect(0, panelY, screenW_, screenH_ - panelY, rgb(0x101B30));
    c.fillRect(0, panelY, screenW_, 2, rgb(0x2C3E50));

    if (live_.state) {
        // --- Live game panel ---
        // Line 1: current player + phase.
        c.drawText(trunc(live_.statusLine1, 72), 16, panelY + 12, 2, rgb(0xECF0F1));
        if (live_.phase == gen::Phase::kExchange) {
            drawExchangePanel(c);
        } else {
            // Line 2: selected / hovered territory info (live owner/units).
            int show = selected_ >= 0 ? selected_ : hovered_;
            std::string line2 = "Ketuk wilayah untuk info.";
            if (show >= 0) {
                const auto& t = pack_.map.territories[static_cast<size_t>(show)];
                const auto& cont = pack_.map.continents[static_cast<size_t>(t.continent)];
                const auto& ts = live_.state->territories[static_cast<size_t>(show)];
                std::string ownerName = "tak bertuan";
                if (ts.owner >= 0 &&
                    ts.owner < static_cast<int>(live_.playerArmySlots.size())) {
                    int slot = live_.playerArmySlots[static_cast<size_t>(ts.owner)];
                    if (slot >= 0 && slot < static_cast<int>(pack_.armies.size()))
                        ownerName = pack_.armies[static_cast<size_t>(slot)].name;
                }
                line2 = t.nameEn + "  (" + cont.nameEn + ")  |  Pemilik: " +
                        ownerName + "  |  Pasukan: " + std::to_string(ts.units);
            }
            c.drawText(trunc(line2, 150), 16, panelY + 34, 1, rgb(0xBDC3C7));
            // Line 3: reinforcement / cards / objective.
            c.drawText(trunc(live_.statusLine3, 150), 16, panelY + 48, 1,
                       rgb(0xBDC3C7));
            // Line 4: last battle, else the phase hint.
            std::string line4 =
                !live_.battleText.empty() ? live_.battleText : live_.phaseHint;
            c.drawText(trunc(line4, 150), 16, panelY + 68, 1, rgb(0x95A5A6));
        }
        // Line 5: controls (always).
        c.drawText("F: pas layar | F5 simpan | F9 muat | R main lagi | S skip | Esc keluar",
                   16, panelY + 82, 1, rgb(0x7F8C8D));
        if (cheatMode_ && live_.phase != gen::Phase::kExchange) {
            c.drawText("MODE CHEAT ON - ketuk tombol keypad di kanan atas; ketuk CHEAT untuk kembali.",
                       16, panelY + 96, 1, rgb(0xF39C12));
        }
    } else {
        // --- Demo schematic panel (headless screenshots) ---
        int show = selected_ >= 0 ? selected_ : hovered_;
        std::string line1 = "ARMIES OF WAR - PETA SKEMA (DEMO)";
        std::string line2 = "Arahkan kursor / klik wilayah untuk memilih. Roda mouse: zoom. Seret: geser.";
        std::string line3 = "F: pas layar.  Klik kanan: batal pilih.";
        if (show >= 0) {
            const auto& t = pack_.map.territories[static_cast<size_t>(show)];
            const auto& cont = pack_.map.continents[static_cast<size_t>(t.continent)];
            std::string nb;
            for (size_t i = 0; i < t.neighbors.size(); ++i) {
                if (i) nb += ", ";
                nb += pack_.map.territories[static_cast<size_t>(t.neighbors[i])].nameEn;
            }
            line1 = t.nameEn + "  (" + cont.nameEn + ")";
            int owner = demo_.owner[static_cast<size_t>(show)];
            std::string ownerName =
                owner >= 0 && owner < static_cast<int>(pack_.armies.size())
                    ? pack_.armies[static_cast<size_t>(owner)].name
                    : "tak bertuan";
            line2 = "Pemilik (demo): " + ownerName + "  |  Pasukan: " +
                    std::to_string(demo_.units[static_cast<size_t>(show)]) +
                    "  |  Benua: " + cont.nameEn;
            line3 = "Tetangga: " + nb;
        }
        c.drawText(line1, 16, panelY + 12, 2, rgb(0xECF0F1));
        c.drawText(line2, 16, panelY + 34, 1, rgb(0xBDC3C7));
        c.drawText(line3, 16, panelY + 48, 1, rgb(0x95A5A6));
        c.drawText("Data: 42 wilayah, 6 benua, 79 edge. Peta skema — artwork peta asli belum di-decode.",
                   16, panelY + 68, 1, rgb(0x7F8C8D));
        c.drawText("Setup pasukan = DEMO (acak round-robin). Setup asli = ST_NEW_GAME_CONFIGURATION (Fase 2b).",
                   16, panelY + 82, 1, rgb(0x7F8C8D));
        if (cheatMode_) {
            c.drawText("MODE CHEAT ON - ketuk tombol keypad di kanan atas; ketuk CHEAT untuk kembali.",
                       16, panelY + 96, 1, rgb(0xF39C12));
        }
    }

    // Right: leader portraits + names (both modes). No current-player
    // highlight yet: the engine's leaderId is the AI leader TYPE
    // (0-2), not a portrait index, and human players have -1 — so
    // there is no verified portrait to highlight until the setup menu
    // assigns named leaders (see TODO.md). The strip itself is the
    // Fase 2 demo rendering (leaders.json slot order).
    int px = screenW_ - 16 - 6 * 104;
    int py = panelY + 10;
    for (size_t i = 0; i < portraits_.size() && i < 6; ++i) {
        int x = px + static_cast<int>(i) * 104;
        if (portraitOk_[i]) {
            c.blit(portraits_[i], x, py, 96, 55);
        } else {
            c.fillRect(x, py, 96, 55, rgb(0x2C3E50));
            c.drawText("?", x + 44, py + 20, 2, rgb(0xECF0F1));
        }
        c.drawRect(x, py, 96, 55, rgb(0x2C3E50));
        const auto& leader = pack_.leaders[i];
        std::string name = leader.name;
        // Truncate to fit 96 px at scale 1 (4 px/char).
        if (static_cast<int>(name.size()) > 22) name = name.substr(0, 21) + ".";
        c.drawText(name, x, py + 60, 1, rgb(0xECF0F1));
    }
    c.drawText("PEMIMPIN", px, py + 76, 1, rgb(0x7F8C8D));
}

void MapView::drawExchangePanel(Canvas& c) {
    // Card slots (5) + TUKAR button, drawn in the bottom panel while
    // the phase is kExchange. Slots are 96x46 (touch target >= 44 px).
    static const char* kTypeLabel[4] = {"T0", "T1", "T2", "WILD"};
    for (int i = 0; i < 5; ++i) {
        Rect b = cardSlotRect(i);
        const auto& slot = live_.hand[static_cast<size_t>(i)];
        c.fillRect(b.x, b.y, b.w, b.h,
                   live_.selectedCards[static_cast<size_t>(i)] ? rgb(0x7E5109)
                                                               : rgb(0x1A2A44));
        c.drawRect(b.x, b.y, b.w, b.h,
                   live_.selectedCards[static_cast<size_t>(i)] ? rgb(0xF39C12)
                                                               : rgb(0x5D6D7E));
        if (slot.row < 0) {
            c.drawText("-", b.x + 44, b.y + 18, 2, rgb(0x5D6D7E));
            continue;
        }
        const char* type = (slot.type >= 0 && slot.type < 4) ? kTypeLabel[slot.type]
                                                             : "?";
        c.drawText(type, b.x + 6, b.y + 6, 2, rgb(0xECF0F1));
        std::string terr = "-";
        if (slot.territory >= 0 &&
            slot.territory < static_cast<int>(pack_.map.territories.size()))
            terr = pack_.map.territories[static_cast<size_t>(slot.territory)].nameEn;
        c.drawText(trunc(terr, 20), b.x + 6, b.y + 28, 1, rgb(0xBDC3C7));
    }
    Rect tb = tradeButtonRect();
    c.fillRect(tb.x, tb.y, tb.w, tb.h, rgb(0x1E8449));
    c.drawRect(tb.x, tb.y, tb.w, tb.h, rgb(0xECF0F1));
    c.drawText("TUKAR", tb.x + 28, tb.y + 18, 1, rgb(0xFFFFFF));
    // Hint line (bottom of the panel).
    c.drawText(trunc(live_.phaseHint, 150), 16, 600 + 96, 1, rgb(0x95A5A6));
}

void MapView::drawActionButton(Canvas& c) {
    if (live_.phaseActionLabel.empty()) return;
    Rect b = phaseActionRect();
    bool isSkip = live_.phaseActionLabel == "SKIP";
    c.fillRect(b.x, b.y, b.w, b.h,
               isSkip ? rgb(0xF39C12) : rgb(0x1E8449));
    c.drawRect(b.x, b.y, b.w, b.h, rgb(0xECF0F1));
    int tw = c.textWidth(live_.phaseActionLabel, 1);
    c.drawText(live_.phaseActionLabel, b.x + (b.w - tw) / 2, b.y + 20, 1,
               isSkip ? rgb(0x1A1A1A) : rgb(0xFFFFFF));
}

MapView::Rect MapView::phaseActionRect() const {
    // Bottom-right of the map area, above the bottom panel.
    // Touch target: 46 px tall (>= 44 px minimum for fingers).
    if (live_.phaseActionLabel.empty()) return Rect{0, 0, 0, 0};
    return Rect{screenW_ - 156, 544, 140, 46};
}

MapView::Rect MapView::tradeButtonRect() const {
    if (!live_.state || live_.phase != gen::Phase::kExchange)
        return Rect{0, 0, 0, 0};
    return Rect{524, 634, 100, 46};
}

MapView::Rect MapView::cardSlotRect(int index) const {
    if (!live_.state || live_.phase != gen::Phase::kExchange)
        return Rect{0, 0, 0, 0};
    if (index < 0 || index >= 5) return Rect{0, 0, 0, 0};
    return Rect{16 + index * 100, 634, 96, 46};
}

int MapView::cardSlotHit(int x, int y) const {
    for (int i = 0; i < 5; ++i) {
        if (cardSlotRect(i).contains(x, y)) return i;
    }
    return -1;
}

MapView::Rect MapView::cheatToggleRect() const {
    // Top-right corner of the map area. Single source of truth for
    // drawing + hit-testing (see the header note).
    // Touch target: 46 px tall (>= 44 px minimum for fingers).
    return Rect{screenW_ - 120, 8, 108, 46};
}

MapView::Rect MapView::cheatKeyRect(int index) const {
    // Keypad buttons stack under the toggle: 100x46, 6 px gap, first
    // button 18 px below the panel top (panel at y=62, first button 80).
    // Touch target: 46 px tall (>= 44 px minimum for fingers).
    if (index < 0 || index >= static_cast<int>(cheatKeys_.size())) return Rect{0, 0, 0, 0};
    return Rect{screenW_ - 116, 80 + index * 52, 100, 46};
}

int MapView::cheatKeyHit(int x, int y) const {
    if (!cheatMode_) return -1;  // keypad hidden while the mode is OFF
    for (int i = 0; i < static_cast<int>(cheatKeys_.size()); ++i) {
        if (cheatKeyRect(i).contains(x, y)) return i;
    }
    return -1;
}

int MapView::cheatKeyMask(int index) const {
    if (index < 0 || index >= static_cast<int>(cheatKeys_.size())) return 0;
    return cheatKeys_[static_cast<size_t>(index)].mask;
}

void MapView::drawCheatUI(Canvas& c) {
    // Toggle button: always visible. ON = amber, OFF = dim slate.
    Rect t = cheatToggleRect();
    c.fillRect(t.x, t.y, t.w, t.h,
               cheatMode_ ? rgb(0xF39C12) : rgb(0x2C3E50));
    c.drawRect(t.x, t.y, t.w, t.h, rgb(0xECF0F1));
    c.drawText(cheatMode_ ? "CHEAT: ON" : "CHEAT: OFF", t.x + 10, t.y + 20, 1,
               cheatMode_ ? rgb(0x1A1A1A) : rgb(0xECF0F1));
    if (!cheatMode_) return;

    // Keypad panel (only while the mode is ON).
    int n = static_cast<int>(cheatKeys_.size());
    int panelX = screenW_ - 120;
    int panelY = 62;
    int panelH = 18 + n * 52 + 4;
    // Sequence hint lines, derived from the loaded cheats (data): each
    // cheat's keys mapped to K-labels, e.g. "K1-K2-K3".
    std::vector<std::string> hints;
    for (const auto& cheat : pack_.cheats) {
        std::string line;
        for (int mask : cheat.keys) {
            for (const auto& k : cheatKeys_) {
                if (k.mask == mask) {
                    if (!line.empty()) line += "-";
                    line += k.label;
                    break;
                }
            }
        }
        if (!line.empty()) hints.push_back(line);
    }
    panelH += static_cast<int>(hints.size()) * 9;
    c.fillRect(panelX, panelY, 108, panelH, rgb(0x141E33));
    c.drawRect(panelX, panelY, 108, panelH, rgb(0x5D6D7E));
    c.drawText("KEYPAD", panelX + 6, panelY + 5, 1, rgb(0xF39C12));
    for (int i = 0; i < n; ++i) {
        Rect b = cheatKeyRect(i);
        c.fillRect(b.x, b.y, b.w, b.h, rgb(0x2C3E50));
        c.drawRect(b.x, b.y, b.w, b.h, rgb(0x5D6D7E));
        const auto& key = cheatKeys_[static_cast<size_t>(i)];
        c.drawText(key.label, b.x + 6, b.y + 8, 2, rgb(0xECF0F1));
        char hex[16];
        std::snprintf(hex, sizeof(hex), "0X%X", static_cast<unsigned>(key.mask));
        c.drawText(hex, b.x + 6, b.y + 28, 1, rgb(0x95A5A6));
    }
    int hy = panelY + 18 + n * 52 + 2;
    for (const auto& hint : hints) {
        c.drawText(hint, panelX + 6, hy, 1, rgb(0x7F8C8D));
        hy += 9;
    }
}

void MapView::render(Canvas& canvas) {
    drawMapArea(canvas);
    drawCheatUI(canvas);
    drawActionButton(canvas);
    drawBottomPanel(canvas);
}

}  // namespace aow
