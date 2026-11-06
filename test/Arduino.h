#pragma once
/**
 * Minimal Arduino.h stub so the pure-logic parts of PropMqtt can be compiled
 * and tested on the host.
 *
 * millis() is fake and settable, which is the entire point: it makes the
 * 24.85-day rollover and staleness cases testable in microseconds instead of
 * requiring a prop to sit on a bench for a month.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

using std::fabsf;
using std::fmodf;
using std::isinf;
using std::isnan;

extern uint32_t g_fakeMillis;
inline uint32_t millis() { return g_fakeMillis; }
inline void setMillis(uint32_t t) { g_fakeMillis = t; }
inline void advanceMillis(uint32_t d) { g_fakeMillis += d; }
