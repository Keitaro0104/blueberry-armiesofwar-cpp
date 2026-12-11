// shell_game.cpp — The playable shell driver. See shell_game.h.
#include "shell_game.h"

#include <algorithm>

namespace aow {

namespace {

// "6 5 4" from stored faces (0..5).
std::string diceString(const std::vector<int>& rolls) {
    if (rolls.empty()) return "-";
    std::string s;
    for (size_t i = 0; i < rolls.size(); ++i) {
        if (i) s += " ";
        s += std::to_string(rolls[i] + 1);
    }
    return s;
}

}  // namespace

ShellGame::ShellGame(const DataPack& pack, Logger* log)
    : pack_(pack), log_(log), engine_(pack, log) {}

bool ShellGame::startNewGame(const gen::GameConfig& cfg, std::string& error) {
    if (!engine_.buildAiTables(error)) return false;
    engine_.newGame(cfg);
    clearSelection();
    lastPhase_ = engine_.phase();
    lastPlayer_ = engine_.currentPlayer();
    lastMessage_ = "Game baru: " + std::to_string(cfg.players) + " pemain, " +
                   std::to_string(cfg.humans) + " manusia, seed " +
                   std::to_string(cfg.seed);
    return true;
}

void ShellGame::clearSelection() {
    battleFrom_ = -1;
    battleTo_ = -1;
    selectedCards_.fill(false);
}

void ShellGame::notePhaseChange() {
    gen::Phase ph = engine_.phase();
    int cp = engine_.currentPlayer();
    if (ph != lastPhase_ || cp != lastPlayer_) {
        clearSelection();
        lastPhase_ = ph;
        lastPlayer_ = cp;
    }
}

bool ShellGame::humanAlive() const {
    const auto& s = engine_.state();
    for (int p = 0; p < s.playerCount; ++p) {
        if (p < static_cast<int>(s.g.size()) && s.g[static_cast<size_t>(p)] == 0 &&
            engine_.territoriesOwned(p) > 0)
            return true;
    }
    return false;
}

std::string ShellGame::phaseName() const {
    switch (engine_.phase()) {
        case gen::Phase::kSetup: return "SETUP";
        case gen::Phase::kExchange: return "TUKAR KARTU";
        case gen::Phase::kDistribute: return "TARUH PASUKAN";
        case gen::Phase::kBattle: return "SERANG";
        case gen::Phase::kMove: return "PINDAH";
        case gen::Phase::kGameOver: return "SELESAI";
    }
    return "?";
}

std::string ShellGame::playerDisplayName(int player) const {
    const auto& s = engine_.state();
    if (player < 0 || player >= static_cast<int>(s.armySlotPerPlayer.size()))
        return "PEMAIN " + std::to_string(player);
    int slot = s.armySlotPerPlayer[static_cast<size_t>(player)];
    // Army name only. The engine's leaderId is the AI leader TYPE
    // (0-2, d.java personality table), NOT the named leader — showing
    // leaders[leaderId] would name the wrong person, and human
    // players have leaderId -1 ("?"). The named leader is chosen at
    // setup (ST_NEW_GAME_CONFIGURATION), which this shell does not
    // have yet.
    if (slot >= 0 && slot < static_cast<int>(pack_.armies.size()))
        return pack_.armies[static_cast<size_t>(slot)].name;
    return "PEMAIN " + std::to_string(player);
}

std::string ShellGame::objectiveText(int player) const {
    const auto& s = engine_.state();
    if (player < 0 || player >= static_cast<int>(s.objective.size())) return "";
    int obj = s.objective[static_cast<size_t>(player)];
    for (const auto& w : pack_.rules.winObjectives) {
        if (w.objective == obj) return w.textEn;
    }
    return "";
}

std::string ShellGame::phaseHint() const {
    if (engine_.isGameOver()) return "Permainan selesai. R: main lagi.";
    if (engine_.isCurrentPlayerAI())
        return "Giliran AI berjalan... Ketuk SKIP untuk lompat / cepat.";
    switch (engine_.phase()) {
        case gen::Phase::kSetup: return "Game belum dimulai.";
        case gen::Phase::kExchange:
            return "Pilih 3 kartu lalu TUKAR, atau SELESAI.";
        case gen::Phase::kDistribute:
            return "Ketuk wilayahmu: +1 pasukan. Bonus benua dulu bila ada.";
        case gen::Phase::kBattle:
            if (engine_.pendingOccupation())
                return "TAKLUK! Ketuk wilayah taklukan untuk pindah pasukan.";
            return "Ketuk sumber (>=2 pasukan), lalu wilayah musuh di sebelahnya.";
        case gen::Phase::kMove:
            return "Ketuk sumber, lalu wilayahmu di sebelahnya untuk pindah.";
        case gen::Phase::kGameOver: return "Permainan selesai. R: main lagi.";
    }
    return "";
}

std::string ShellGame::lastBattleText() const {
    const auto& b = engine_.lastBattle();
    if (b.attackerRolls.empty() && b.defenderRolls.empty() &&
        b.attackerLosses == 0 && b.defenderLosses == 0)
        return "";
    std::string s = "DADU " + diceString(b.attackerRolls) + " VS " +
                    diceString(b.defenderRolls) + " | -" +
                    std::to_string(b.attackerLosses) + "/-" +
                    std::to_string(b.defenderLosses);
    if (b.conquered) s += " TAKLUK!";
    return s;
}

std::array<LiveCardSlot, 5> ShellGame::handView() const {
    std::array<LiveCardSlot, 5> out;
    int p = engine_.currentPlayer();
    const auto& s = engine_.state();
    if (p < 0 || p >= static_cast<int>(s.cardHands.size())) return out;
    const auto& hand = s.cardHands[static_cast<size_t>(p)];
    for (int i = 0; i < 5; ++i) {
        int row = hand[static_cast<size_t>(i)];
        if (row < 0) continue;
        int cardId = s.extraRows[static_cast<size_t>(row)][0];
        out[static_cast<size_t>(i)].row = row;
        out[static_cast<size_t>(i)].type = engine_.cardType(cardId);
        out[static_cast<size_t>(i)].territory = engine_.cardTerritory(cardId);
    }
    return out;
}

std::string ShellGame::statusLine1() const {
    int p = engine_.currentPlayer();
    std::string s = playerDisplayName(p);
    if (engine_.isCurrentPlayerAI()) s += " (AI)";
    s += " | " + phaseName();
    return s;
}

std::string ShellGame::statusLine3() const {
    int p = engine_.currentPlayer();
    int b = engine_.reinforcement();
    std::string s = "Pasukan: ";
    s += (b >= 0) ? std::to_string(b) : "-";
    int bonus = 0;
    for (int c = 0; c < 6; ++c) bonus += engine_.continentBonusRemaining(c);
    s += " | Bonus benua: " + std::to_string(bonus);
    s += " | Kartu: " + std::to_string(engine_.handSize(p)) + "/5";
    std::string obj = objectiveText(p);
    if (obj.size() > 48) obj = obj.substr(0, 47) + ".";
    s += " | Objektif: " + obj;
    return s;
}

std::string ShellGame::phaseActionLabel() const {
    if (engine_.isGameOver()) return "";
    if (engine_.isCurrentPlayerAI()) return "SKIP";
    switch (engine_.phase()) {
        case gen::Phase::kExchange: return "SELESAI";
        case gen::Phase::kBattle:
            return engine_.pendingOccupation() ? "" : "AKHIRI SERANG";
        case gen::Phase::kMove: return "AKHIRI GILIRAN";
        default: return "";
    }
}

// --- tap actions ------------------------------------------------------------

bool ShellGame::hasEnemyNeighbour(int player, int territory) const {
    for (int n : pack_.map.adjacency[static_cast<size_t>(territory)]) {
        if (!engine_.owns(player, n)) return true;
    }
    return false;
}

bool ShellGame::hasFriendlyNeighbour(int player, int territory) const {
    for (int n : pack_.map.adjacency[static_cast<size_t>(territory)]) {
        if (engine_.owns(player, n)) return true;
    }
    return false;
}

std::string ShellGame::tapTerritory(int territory) {
    notePhaseChange();
    if (territory < 0 || territory >= 42) return "";
    if (engine_.isGameOver()) {
        int w = engine_.winner();
        return w >= 0 ? "Permainan selesai - pemenang: " + playerDisplayName(w)
                      : "Permainan selesai.";
    }
    if (engine_.isCurrentPlayerAI()) return "Giliran AI - tunggu sebentar.";
    switch (engine_.phase()) {
        case gen::Phase::kExchange: return "";  // info only
        case gen::Phase::kDistribute: return tapDistribute(territory);
        case gen::Phase::kBattle: return tapBattle(territory);
        case gen::Phase::kMove: return tapMove(territory);
        default: return "";
    }
}

std::string ShellGame::tapDistribute(int territory) {
    int p = engine_.currentPlayer();
    std::string err;
    const auto& t = pack_.map.territories[static_cast<size_t>(territory)];
    // A continent bonus for this territory's continent goes first.
    int tc = engine_.territoryContinent(territory);
    if (tc >= 0 && engine_.continentBonusRemaining(tc) > 0) {
        if (!engine_.distributeContinent(tc, territory, 1, err))
            return "Gagal: " + err;
        int left = engine_.reinforcement();
        for (int c = 0; c < 6; ++c) left += engine_.continentBonusRemaining(c);
        return "+1 " + t.nameEn + " (bonus benua, sisa " + std::to_string(left) + ")";
    }
    // Any continent bonus still pending elsewhere blocks the base pool.
    for (int c = 0; c < 6; ++c) {
        if (engine_.continentBonusRemaining(c) > 0) {
            return "Tempatkan bonus benua " +
                   pack_.map.continents[static_cast<size_t>(c)].nameEn + " dulu.";
        }
    }
    if (!engine_.owns(p, territory)) return "Bukan wilayahmu.";
    if (!engine_.distribute(territory, 1, err)) return "Gagal: " + err;
    int left = engine_.reinforcement();
    for (int c = 0; c < 6; ++c) left += engine_.continentBonusRemaining(c);
    return "+1 " + t.nameEn + " (sisa " + std::to_string(left) + ")";
}

std::string ShellGame::tapBattle(int territory) {
    int p = engine_.currentPlayer();
    const auto& t = pack_.map.territories[static_cast<size_t>(territory)];
    if (engine_.pendingOccupation()) {
        if (territory != battleTo_) {
            return "Okupasi dulu: ketuk " +
                   pack_.map.territories[static_cast<size_t>(battleTo_)].nameEn +
                   " untuk pindah pasukan.";
        }
        int srcUnits = engine_.state().territories[static_cast<size_t>(battleFrom_)].units;
        int maxW = std::max(1, std::min(srcUnits - 1, 3));
        std::string err;
        if (!engine_.occupy(maxW, err)) return "Okupasi gagal: " + err;
        std::string msg =
            "Pindah " + std::to_string(maxW) + " pasukan ke " + t.nameEn + ".";
        battleFrom_ = -1;
        battleTo_ = -1;
        return msg;
    }
    if (battleFrom_ < 0) {
        if (!engine_.owns(p, territory) ||
            engine_.state().territories[static_cast<size_t>(territory)].units <= 1 ||
            !hasEnemyNeighbour(p, territory)) {
            return "Tidak bisa menyerang dari " + t.nameEn +
                   " (butuh >=2 pasukan + tetangga musuh).";
        }
        battleFrom_ = territory;
        return "Sumber: " + t.nameEn + " - ketuk wilayah musuh di sebelahnya.";
    }
    if (territory == battleFrom_) {
        battleFrom_ = -1;
        return "Batal pilih sumber.";
    }
    std::string err;
    if (!engine_.selectAttack(battleFrom_, territory, err)) {
        return "Serangan gagal: " + err;
    }
    battleTo_ = territory;
    gen::BattleOutcome out = engine_.attack(err);
    if (!err.empty()) {
        battleTo_ = -1;
        return "Serangan gagal: " + err;
    }
    std::string msg = "Serang " +
                      pack_.map.territories[static_cast<size_t>(battleFrom_)].nameEn +
                      " -> " + t.nameEn + ": " + lastBattleText();
    if (out.conquered) {
        msg += " Ketuk " + t.nameEn + " untuk pindah pasukan.";
    } else {
        battleTo_ = -1;
        if (engine_.state().territories[static_cast<size_t>(battleFrom_)].units <= 1)
            battleFrom_ = -1;
    }
    return msg;
}

std::string ShellGame::tapMove(int territory) {
    int p = engine_.currentPlayer();
    const auto& t = pack_.map.territories[static_cast<size_t>(territory)];
    if (battleFrom_ < 0) {
        if (!engine_.owns(p, territory) ||
            engine_.movableUnits(territory) <= 0 ||
            !hasFriendlyNeighbour(p, territory)) {
            return "Tidak bisa pindah dari " + t.nameEn + ".";
        }
        battleFrom_ = territory;
        return "Sumber pindah: " + t.nameEn +
               " - ketuk wilayahmu di sebelahnya.";
    }
    if (territory == battleFrom_) {
        battleFrom_ = -1;
        return "Batal pilih sumber.";
    }
    int count = engine_.movableUnits(battleFrom_);
    std::string err;
    if (!engine_.moveUnits(battleFrom_, territory, count, err)) {
        return "Pindah gagal: " + err;
    }
    std::string msg = "Pindah " + std::to_string(count) + " pasukan: " +
                      pack_.map.territories[static_cast<size_t>(battleFrom_)].nameEn +
                      " -> " + t.nameEn + ".";
    battleFrom_ = -1;
    return msg;
}

std::string ShellGame::tapCardSlot(int handSlot) {
    notePhaseChange();
    if (engine_.phase() != gen::Phase::kExchange) return "";
    if (handSlot < 0 || handSlot >= 5) return "";
    auto hand = handView();
    if (hand[static_cast<size_t>(handSlot)].row < 0) return "";
    selectedCards_[static_cast<size_t>(handSlot)] =
        !selectedCards_[static_cast<size_t>(handSlot)];
    int n = 0;
    for (bool s : selectedCards_)
        if (s) ++n;
    if (n > 3) {
        // Toggling on a 4th card: revert.
        selectedCards_[static_cast<size_t>(handSlot)] = false;
        return "Maksimal 3 kartu.";
    }
    return selectedCards_[static_cast<size_t>(handSlot)]
               ? "Kartu dipilih (" + std::to_string(n) + "/3)."
               : "Kartu dibatalkan (" + std::to_string(n) + "/3).";
}

std::string ShellGame::pressTrade() {
    notePhaseChange();
    if (engine_.phase() != gen::Phase::kExchange) return "";
    int p = engine_.currentPlayer();
    std::vector<int> rows;
    auto hand = handView();
    for (int i = 0; i < 5; ++i) {
        if (selectedCards_[static_cast<size_t>(i)])
            rows.push_back(hand[static_cast<size_t>(i)].row);
    }
    if (rows.size() != 3) return "Pilih tepat 3 kartu untuk ditukar.";
    std::string err;
    int value = engine_.tradeCards(p, rows[0], rows[1], rows[2], err);
    if (value < 0) return "Tukar gagal: " + err;
    clearSelection();
    return "Tukar kartu: +" + std::to_string(value) + " pasukan.";
}

std::string ShellGame::pressPhaseAction() {
    notePhaseChange();
    if (engine_.isGameOver()) return "";
    if (engine_.isCurrentPlayerAI()) return pressSkip();
    switch (engine_.phase()) {
        case gen::Phase::kExchange: {
            std::string err;
            if (!engine_.confirmExchangeDone(err)) return "Tukar gagal: " + err;
            return "Fase tukar selesai - taruh pasukan.";
        }
        case gen::Phase::kBattle:
            if (engine_.pendingOccupation())
                return "Okupasi dulu: ketuk wilayah taklukan.";
            engine_.endBattlePhase();
            return "Fase serang selesai - fase pindah.";
        case gen::Phase::kMove:
            engine_.endTurn();
            return "Giliran selesai.";
        default:
            return "";
    }
}

std::string ShellGame::pressSkip() {
    notePhaseChange();
    if (engine_.isGameOver()) return "";
    bool wasAI = engine_.isCurrentPlayerAI();
    gen::Phase before = engine_.phase();
    int beforePlayer = engine_.currentPlayer();
    bool pendingBefore = engine_.pendingOccupation();
    engine_.pressSkipKey();
    if (wasAI) {
        return engine_.flagQ() ? "SKIP: lompat ke ringkasan giliran AI"
                               : "SKIP: fast-forward giliran AI";
    }
    if (before == gen::Phase::kBattle && pendingBefore)
        return "Okupasi dulu: ketuk wilayah taklukan.";
    if (before == gen::Phase::kBattle && engine_.phase() == gen::Phase::kMove)
        return "Fase serang selesai - fase pindah.";
    if (before == gen::Phase::kMove &&
        engine_.currentPlayer() != beforePlayer)
        return "Giliran selesai.";
    return "SKIP: tidak ada efek di fase ini.";
}

void ShellGame::runAiTurn(
    const std::function<void(gen::GameEngine&, const std::string&)>& onStep) {
    engine_.runAiTurn(onStep);
    clearSelection();
}

}  // namespace aow
