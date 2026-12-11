// gen/save_state.cpp — l.java, translated. See save_state.h.
#include "gen/save_state.h"

#include "gen/glu_archive.h"

namespace aow::gen {

void GameState::reset(int territoryCount) {
    // l.b(): D=3, b=2, E=0, n = new int[6][o.a.length] (6 continents),
    // p = new boolean[o.b.length] (42 territories), v = new int[6],
    // G=0, H=false, c = {-1 x6}, d = {false x6}.
    playerCount = 3;
    humanPlayers = 2;
    difficulty = 0;
    multiplayer = false;
    chosenArmySlots.fill(-1);
    eliminatedFlag.fill(false);
    armySlotPerPlayer.assign(static_cast<size_t>(playerCount), -1);
    leaderId.assign(static_cast<size_t>(playerCount), -1);
    g.assign(static_cast<size_t>(playerCount), 1);
    g[0] = 0;
    aiFlagI.assign(static_cast<size_t>(playerCount), false);
    aiFlagJ.assign(static_cast<size_t>(playerCount), false);
    k.assign(static_cast<size_t>(playerCount), -1);
    objective.assign(static_cast<size_t>(playerCount), -1);
    cardHands.assign(static_cast<size_t>(playerCount), {-1, -1, -1, -1, -1});
    extraRows.clear();
    territories.assign(static_cast<size_t>(territoryCount), TerritoryState{});
    for (auto& row : continentCounts) row.fill(0);
    territoryFlags.assign(static_cast<size_t>(territoryCount), false);
    deckPointer = 0;
    r = -1;
    conqueredThisTurn = false;
    t = -1;
    u = 0;
    v.fill(0);
    w = -1;
    x.assign(static_cast<size_t>(playerCount), 0);
    y = false;
    z.clear();
    A = -1;
    B = -1;
    C = false;
    cardTradeBonusFlag = false;
    G = 0;
    currentPlayer = 0;
    engineD = 0;
    engineF = 0;
    engineE = 0;
    savedParam = 0;
    engineFlags.fill(false);
}

void GameState::recomputeCounts(const std::vector<int>& territoryContinent) {
    for (auto& row : continentCounts) row.fill(0);
    for (size_t i = 0; i < territories.size(); ++i) {
        int owner = territories[i].owner;
        if (owner < 0 || owner >= 6) continue;
        int cont = (i < territoryContinent.size()) ? territoryContinent[i] : -1;
        if (cont < 0 || cont >= 6) continue;
        continentCounts[static_cast<size_t>(owner)][static_cast<size_t>(cont)]++;
    }
}

bool GameState::save(std::vector<uint8_t>& out, std::string& /*error*/) const {
    // Field order = l.a(DataOutputStream, int var2), verbatim.
    BigEndianWriter w;
    w.i32(playerCount);  // D
    for (int i = 0; i < playerCount; ++i) w.i32(armySlotPerPlayer.at(static_cast<size_t>(i)));
    for (int i = 0; i < playerCount; ++i) {
        w.i32(leaderId.at(static_cast<size_t>(i)));
        w.boolean(aiFlagI.at(static_cast<size_t>(i)));
        w.boolean(aiFlagJ.at(static_cast<size_t>(i)));
    }
    for (int i = 0; i < playerCount; ++i) w.i32(objective.at(static_cast<size_t>(i)));
    for (int i = 0; i < playerCount; ++i)
        for (int s = 0; s < 5; ++s) w.i32(cardHands.at(static_cast<size_t>(i))[s]);
    for (const auto& row : extraRows) {
        w.i32(row[0]);
        w.i32(row[1]);
    }
    for (const auto& t : territories) {
        w.i32(t.owner);
        w.i32(t.units);
    }
    for (bool f : engineFlags) w.boolean(f);
    w.i32(deckPointer);  // q: deck scan pointer (h.o)
    w.i32(r);
    w.boolean(conqueredThisTurn);  // s: conquered this turn
    w.i32(t);
    w.i8(u);
    for (int val : v) w.i32(val);
    w.i32(this->w);
    w.boolean(y);
    w.i32(A);
    w.i32(B);
    w.i32(difficulty);  // E
    w.boolean(cardTradeBonusFlag);  // F
    w.i32(currentPlayer);  // h.ad
    w.i32(savedParam);     // var2
    w.i32(engineD);        // h.d
    w.i32(engineF);        // h.f
    w.i32(engineE);        // h.e
    w.i32(G);
    out = w.bytes();
    return true;
}

bool GameState::load(const std::vector<uint8_t>& bytes, std::string& error,
                     int extraRowCount) {
    // Field order = l.a(DataInputStream), verbatim.
    BigEndianReader r(bytes);
    auto need = [&error](bool ok, const char* what) {
        if (!ok) error = std::string("save: truncated at ") + what;
        return ok;
    };
    int32_t D = 0;
    if (!need(r.i32(D), "D")) return false;
    if (D < 1 || D > 6) {
        error = "save: implausible player count";
        return false;
    }
    reset();
    playerCount = D;
    armySlotPerPlayer.assign(static_cast<size_t>(D), 0);
    for (int i = 0; i < D; ++i)
        if (!need(r.i32(armySlotPerPlayer[static_cast<size_t>(i)]), "f[]")) return false;
    leaderId.assign(static_cast<size_t>(D), 0);
    aiFlagI.assign(static_cast<size_t>(D), false);
    aiFlagJ.assign(static_cast<size_t>(D), false);
    g.assign(static_cast<size_t>(D), 1);
    k.assign(static_cast<size_t>(D), -1);
    for (int i = 0; i < D; ++i) {
        if (!need(r.i32(leaderId[static_cast<size_t>(i)]), "h[]")) return false;
        bool ih = false, ia = false;
        if (!need(r.boolean(ih), "i[]")) return false;
        if (!need(r.boolean(ia), "j[]")) return false;
        aiFlagI[static_cast<size_t>(i)] = ih;
        aiFlagJ[static_cast<size_t>(i)] = ia;
    }
    g[0] = 0;  // l.java load: this.g[0] = 0
    objective.assign(static_cast<size_t>(D), 0);
    for (int i = 0; i < D; ++i)
        if (!need(r.i32(objective[static_cast<size_t>(i)]), "o[]")) return false;
    cardHands.assign(static_cast<size_t>(D), {});
    for (int i = 0; i < D; ++i)
        for (int s = 0; s < 5; ++s)
            if (!need(r.i32(cardHands[static_cast<size_t>(i)][s]), "m[][]")) return false;
    // l[][]: deck rows (l.l). The row count is engine-set (h.m allocates
    // aC = 44 rows at new game); the caller passes it, and the loader
    // reads exactly that many rows (2 ints each) before the territory
    // block -- otherwise the territory data misaligns (Fase 2b TODO).
    if (extraRowCount < 0 || extraRowCount > 256) {
        error = "save: implausible deck row count";
        return false;
    }
    extraRows.assign(static_cast<size_t>(extraRowCount), {0, 0});
    for (int i = 0; i < extraRowCount; ++i) {
        int32_t c0 = 0, c1 = 0;
        if (!need(r.i32(c0), "l[][0]")) return false;
        if (!need(r.i32(c1), "l[][1]")) return false;
        extraRows[static_cast<size_t>(i)] = {c0, c1};
    }
    territories.assign(42, TerritoryState{});
    for (size_t i = 0; i < territories.size(); ++i) {
        int32_t owner = 0, units = 0;
        if (!need(r.i32(owner), "territory owner")) return false;
        if (!need(r.i32(units), "territory units")) return false;
        territories[i].owner = owner;
        territories[i].units = units;
    }
    for (int i = 0; i < 18; ++i) {
        bool f = false;
        if (!need(r.boolean(f), "engineFlags")) return false;
        engineFlags[static_cast<size_t>(i)] = f;
        if (f) C = true;
    }
    int32_t q = 0;
    if (!need(r.i32(q), "q")) return false;
    deckPointer = q;
    if (!need(r.i32(this->r), "r")) return false;
    if (!need(r.boolean(conqueredThisTurn), "s")) return false;
    if (!need(r.i32(t), "t")) return false;
    int8_t uu = 0;
    if (!need(r.i8(uu), "u")) return false;
    u = uu;
    for (int i = 0; i < 6; ++i) {
        int32_t val = 0;
        if (!need(r.i32(val), "v[]")) return false;
        v[static_cast<size_t>(i)] = val;
    }
    if (!need(r.i32(w), "w")) return false;
    if (!need(r.boolean(y), "y")) return false;
    if (!need(r.i32(A), "A")) return false;
    if (!need(r.i32(B), "B")) return false;
    int32_t E = 0;
    if (!need(r.i32(E), "E")) return false;
    difficulty = E;
    if (!need(r.boolean(cardTradeBonusFlag), "F")) return false;
    if (!need(r.i32(currentPlayer), "h.ad")) return false;
    if (!need(r.i32(savedParam), "var2")) return false;
    if (!need(r.i32(engineD), "h.d")) return false;
    if (!need(r.i32(engineF), "h.f")) return false;
    if (!need(r.i32(engineE), "h.e")) return false;
    if (!need(r.i32(G), "G")) return false;
    return true;
}

}  // namespace aow::gen
