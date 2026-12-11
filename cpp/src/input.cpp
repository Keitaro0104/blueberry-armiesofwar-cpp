// input.cpp — Abstract input events. See input.h.
#include "input.h"

#include <algorithm>

#include "render/map_view.h"

namespace aow {

std::vector<CheatKeyDef> cheatKeysFromPack(const DataPack& pack) {
    std::vector<CheatKeyDef> keys;
    // Cheats in id order so the labels are stable (K1 = first mask of
    // the lowest-id cheat, ...).
    std::vector<const Cheat*> ordered;
    for (const auto& c : pack.cheats) ordered.push_back(&c);
    std::sort(ordered.begin(), ordered.end(),
              [](const Cheat* a, const Cheat* b) { return a->id < b->id; });
    for (const Cheat* c : ordered) {
        for (int mask : c->keys) {
            bool seen = false;
            for (const auto& k : keys) {
                if (k.mask == mask) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                CheatKeyDef def;
                def.mask = mask;
                def.label = "K" + std::to_string(keys.size() + 1);
                keys.push_back(def);
            }
        }
    }
    return keys;
}

const char* cheatEffectName(gen::CheatEffect effect) {
    switch (effect) {
        case gen::CheatEffect::ToggleFlagQ:
            return "cheat 0: flag h.q ditoggle";
        case gen::CheatEffect::DealFiveCards:
            return "cheat 1: 5 kartu dibagikan";
        case gen::CheatEffect::RiggedDiceOn:
            return "cheat 2: dadu curang ON";
        case gen::CheatEffect::RiggedDiceOff:
            return "cheat 2: dadu curang OFF";
        default:
            return "";
    }
}

namespace {
// Maps a fired cheat id to its engine effect (q.a). Codes 0-2 are the
// q.java effects; a mod-added code has no engine effect yet (Fase 2b).
gen::CheatEffect effectForId(int id, bool toggledOn) {
    switch (id) {
        case 0:
            return gen::CheatEffect::ToggleFlagQ;
        case 1:
            return gen::CheatEffect::DealFiveCards;
        case 2:
            return toggledOn ? gen::CheatEffect::RiggedDiceOn
                             : gen::CheatEffect::RiggedDiceOff;
        default:
            return gen::CheatEffect::None;
    }
}
}  // namespace

CheatInput::CheatInput(const std::vector<Cheat>& cheats) {
    std::vector<const Cheat*> ordered;
    for (const auto& c : cheats) {
        if (!c.keys.empty()) ordered.push_back(&c);
    }
    std::sort(ordered.begin(), ordered.end(),
              [](const Cheat* a, const Cheat* b) { return a->id < b->id; });
    std::vector<std::vector<int>> sequences;
    for (const Cheat* c : ordered) {
        sequences.push_back(c->keys);
        codeIds_.push_back(c->id);
    }
    detector_ = gen::CheatDetector(std::move(sequences));
}

CheatInput::CheatInput() {
    codeIds_ = {0, 1, 2};
    detector_ = gen::CheatDetector();
}

gen::CheatEffect CheatInput::onEvent(const InputEvent& ev, Logger& log) {
    if (ev.kind == InputEventKind::CheatModeToggle) {
        cheatMode_ = !cheatMode_;
        log.info(std::string("cheat mode ") +
                 (cheatMode_ ? "ON — keypad aktif"
                             : "OFF — kembali ke permainan normal"));
        if (!cheatMode_) {
            // Leaving cheat mode abandons a half-entered sequence.
            detector_.resetMatcher();
        }
        return gen::CheatEffect::None;
    }
    if (ev.kind != InputEventKind::CheatKey) {
        return gen::CheatEffect::None;  // pointer events: not our business
    }
    if (!cheatMode_) {
        log.warn("cheat key ignored — cheat mode OFF (keypad hidden)");
        return gen::CheatEffect::None;
    }
    lastFiredCheatId_ = -1;
    int pos = detector_.pollCode(ev.mask);
    if (pos < 0) return gen::CheatEffect::None;
    int id = codeIds_[static_cast<size_t>(pos)];
    lastFiredCheatId_ = id;
    bool toggledOn = detector_.armed(pos);
    gen::CheatEffect fx = effectForId(id, toggledOn);
    if (fx == gen::CheatEffect::RiggedDiceOn) riggedDice_ = true;
    if (fx == gen::CheatEffect::RiggedDiceOff) riggedDice_ = false;
    if (fx != gen::CheatEffect::None) {
        log.info(std::string("cheat fired: ") + cheatEffectName(fx));
    } else {
        // A mod-added cheat fired: the sequence matched. Whether it
        // has an engine effect depends on its effect_spec in
        // cheats.json — the shell forwards the id to
        // GameEngine::fireCheat(id) (Fase 2b).
        log.info("cheat id " + std::to_string(id) + " fired");
    }
    return fx;
}

InputEvent routePointerDown(const MapView& view, int x, int y) {
    if (view.cheatToggleHit(x, y)) {
        return InputEvent{InputEventKind::CheatModeToggle, x, y, 0};
    }
    int key = view.cheatKeyHit(x, y);
    if (key >= 0) {
        return InputEvent{InputEventKind::CheatKey, x, y, view.cheatKeyMask(key)};
    }
    return InputEvent{InputEventKind::PointerDown, x, y, 0};
}

}  // namespace aow
