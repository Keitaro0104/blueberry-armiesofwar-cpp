// gen/cheat_detector.cpp — q.java, translated. See cheat_detector.h.
#include "gen/cheat_detector.h"

namespace aow::gen {

CheatDetector::CheatDetector() : CheatDetector(kCheatSequences) {}

CheatDetector::CheatDetector(std::vector<std::vector<int>> sequences)
    : sequences_(std::move(sequences)) {
    reset();
}

void CheatDetector::reset() {
    resetMatcher();
    toggled_.assign(sequences_.size(), false);
}

void CheatDetector::resetMatcher() {
    possible_.assign(sequences_.size(), true);
    positions_.assign(sequences_.size(), 0);
}

bool CheatDetector::armed(int code) const {
    if (code < 0 || code >= static_cast<int>(sequences_.size())) return false;
    return toggled_[static_cast<size_t>(code)];
}

int CheatDetector::pollCode(int keyMask) {
    // q.c(): only runs when some key is down (h.cw != 0).
    if (keyMask == 0) return -1;
    bool anyMatched = false;
    int fired = -1;
    for (size_t code = 0; code < sequences_.size(); ++code) {
        if (!possible_[code]) continue;
        const auto& seq = sequences_[code];
        if (positions_[code] < static_cast<int>(seq.size()) &&
            (keyMask & seq[static_cast<size_t>(positions_[code])]) != 0) {
            anyMatched = true;
            ++positions_[code];
            if (positions_[code] >= static_cast<int>(seq.size())) {
                fired = static_cast<int>(code);  // last completing code wins
            }
        } else {
            possible_[code] = false;
        }
    }
    if (anyMatched) {
        if (fired >= 0) {
            // q.a(code): fire the effect, then reset the matcher (d()).
            toggled_[static_cast<size_t>(fired)] = !toggled_[static_cast<size_t>(fired)];
            if (fired == 1) {
                toggled_[static_cast<size_t>(fired)] = false;  // code 1: one-shot
            }
            resetMatcher();
            return fired;
        }
        return -1;
    }
    // No code matched at this position: reset the matcher (d()).
    resetMatcher();
    return -1;
}

CheatEffect CheatDetector::poll(int keyMask) {
    int code = pollCode(keyMask);
    if (code < 0) return CheatEffect::None;
    // The effect mapping is q.a()'s, by code index. A mod-added code
    // (index 3+) has no engine effect yet — see the header note.
    if (code == 0) return CheatEffect::ToggleFlagQ;
    if (code == 1) return CheatEffect::DealFiveCards;
    if (code == 2) {
        return toggled_[static_cast<size_t>(code)] ? CheatEffect::RiggedDiceOn
                                                   : CheatEffect::RiggedDiceOff;
    }
    return CheatEffect::None;
}

}  // namespace aow::gen
