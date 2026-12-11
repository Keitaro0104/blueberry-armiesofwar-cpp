// gen/fixed_math.cpp — g.java static initializer, translated.
#include "gen/fixed_math.h"

namespace aow::gen {

namespace {
int g_table[65];
bool g_tableReady = false;

void initTable() {
    if (g_tableReady) return;
    g_table[0] = 0;
    g_table[1] = 26350943;
    for (int i = 2; i < 65; ++i) {
        g_table[i] = static_cast<int>(
            (static_cast<int64_t>(g_table[i - 1]) * 2146836866LL >> 30) - g_table[i - 2]);
    }
    for (int i = 0; i < 65; ++i) {
        g_table[i] = (g_table[i] + 8388608) >> 24;
    }
    g_tableReady = true;
}
}  // namespace

const int* sineTable() {
    initTable();
    return g_table;
}

int fixedSin(int angle) {
    initTable();
    angle &= 255;
    if (angle < 128) {
        return angle < 64 ? g_table[angle] : g_table[128 - angle];
    }
    return angle < 192 ? -g_table[angle - 128] : -g_table[256 - angle];
}

int fixedCos(int angle) {
    initTable();
    angle &= 255;
    if (angle < 128) {
        return angle < 64 ? g_table[64 - angle] : -g_table[angle - 64];
    }
    return angle < 192 ? -g_table[192 - angle] : g_table[angle - 192];
}

}  // namespace aow::gen
