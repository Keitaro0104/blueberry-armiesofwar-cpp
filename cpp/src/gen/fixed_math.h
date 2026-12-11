// gen/fixed_math.h — Mechanical translation of g.java (Glu fixed-point math).
//
// g.java is the Glu framework's fixed-point math helper: 6-bit fixed point
// (a(x) = x << 6), a 65-entry sine table built by a linear recurrence in
// the static initializer, and sin/cos/tan helpers over a 0-255 angle
// (b = sin, c = cos, d = a(b, c) = fixed-point tan).
// Translated 1:1, including the static-init recurrence. The table values
// are computed at first use (initTable), not pasted as literals, so the
// translation stays checkable against g.java.
// NOTE: g.java's static block also builds a private atan lookup (fields
// b/c/d/e — tan table of 1024 bytes, e = 0) with no public method in this
// decompile; it is not translated here (nothing calls it from the public
// API). If a caller is found in h.java, add it then — see TODO.md.
#pragma once
#include <cstdint>

namespace aow::gen {

// Fixed-point scale: 6 bits (g.a(int) = var0 << 6).
inline constexpr int kFixedShift = 6;

// g.a(int): to fixed point.
inline int toFixed(int x) { return x << kFixedShift; }

// g.a(int, int): fixed-point division (var0 << 12) / var1 >> 6.
inline int fixedDiv(int x, int y) {
    return static_cast<int>(((static_cast<int64_t>(x) << 12) / y) >> 6);
}

// g.e(int): abs.
inline int absVal(int x) { return x < 0 ? -x : x; }

// g.f(int): (x + 32) >> 6 — round to nearest integer.
inline int fixedRound(int x) { return (x + 32) >> 6; }

// g.g(int): (x + 63) >> 6 — round up.
inline int fixedCeil(int x) { return (x + 63) >> 6; }

// The 65-entry sine table (g.a[]). Built exactly like the static block:
// a[0]=0, a[1]=26350943, a[i] = (a[i-1]*2146836866L >> 30) - a[i-2],
// then a[i] = (a[i] + 8388608) >> 24.
const int* sineTable();

// g.b(int): sin over a 0-255 angle.
int fixedSin(int angle);
// g.c(int): cos over a 0-255 angle.
int fixedCos(int angle);
// g.d(int): a(b(x), c(x)) — fixed-point tan.
inline int fixedTan(int angle) { return fixedDiv(fixedSin(angle), fixedCos(angle)); }

}  // namespace aow::gen
