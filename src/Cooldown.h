#pragma once
#include <Arduino.h>

/**
 * A gate that re-arms after a delay.
 *
 * Immune to millis() rollover AND to arbitrarily long idle periods. The usual
 * way to write this -- store a deadline, compare `millis() - deadline >= 0`,
 * and only rewrite the deadline when something happens -- breaks after 24.85
 * days (2^31 ms) of inactivity, because the stored deadline ages out of the
 * range where the comparison is meaningful and the gate latches shut for
 * another 24.85 days.
 *
 * ready() avoids that by re-anchoring the deadline every time it finds it has
 * passed, so the stored value is never more than one loop() iteration stale.
 * The only requirement is that ready() be called at least once per 24 days,
 * which is trivially true for anything driven from loop().
 *
 * Call it unconditionally and branch on the result:
 *
 *      if (gate.ready()) { ... }          // correct
 *      if (someCondition && gate.ready()) // ALSO correct (short-circuit is
 *                                         // fine; the gate is not armed)
 *      if (someCondition) { gate.ready(); }  // DANGEROUS if someCondition can
 *                                            // stay false for weeks
 */
class Cooldown {
	uint32_t m_due = 0;

public:
	/** Anchor to the current time, ready to fire. Call from begin(). */
	void begin() { m_due = millis(); }

	/** Block for `ms` milliseconds from now. */
	void start(uint32_t ms) { m_due = millis() + ms; }

	/** Become ready immediately. */
	void clear() { m_due = millis(); }

	/** True once the cooldown has elapsed. Safe to call as often as you like. */
	bool ready() {
		uint32_t now = millis();
		// Unsigned subtraction (defined modular wraparound), then a signed
		// compare. Doing the subtraction in signed ints would be overflow UB.
		if ((int32_t)(now - m_due) < 0) {
			return false;
		}
		m_due = now;
		return true;
	}
};

/**
 * A one-shot timer. Unlike Cooldown, "expired" is an edge rather than a state,
 * so fired() returns true exactly once per arm().
 *
 * One-shots are inherently safe against the staleness problem above, because
 * the armed flag guarantees the deadline was written recently -- but only if
 * you always arm() with a fresh deadline, which this class enforces.
 */
class OneShot {
	uint32_t m_at = 0;
	bool m_armed = false;

public:
	void arm(uint32_t ms) {
		m_at = millis() + ms;
		m_armed = true;
	}
	void disarm() { m_armed = false; }
	bool armed() const { return m_armed; }

	/** True exactly once, on the first call after the timer expires. */
	bool fired() {
		if (!m_armed || (int32_t)(millis() - m_at) < 0) {
			return false;
		}
		m_armed = false;
		return true;
	}
};
