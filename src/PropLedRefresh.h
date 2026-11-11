#pragma once
#include <Arduino.h>

#include "Cooldown.h"

class PropNode;

/**
 * Pushes the FastLED buffer to the strip once per loop, on a cooldown.
 *
 * One of these per sketch, regardless of how many segments carve up the
 * strip -- FastLED.show() is global, so having each segment call it would
 * mean one full refresh per segment that happened to change.
 *
 *      PropLedRefresh ledRefresh;        // 30ms, i.e. ~33 Hz
 *      ...
 *      ledRefresh.attach(node);
 *
 * It refreshes unconditionally rather than tracking whether anything changed.
 * That costs a little time and buys back two real behaviours: a strip
 * unplugged and plugged back in lights up again on its own, and a glitch on
 * the data line heals on the next refresh instead of leaving the strip stuck
 * dark until something happens to send a new colour.
 *
 * The cooldown is there because show() blocks for roughly 30us per LED, so on
 * a long strip calling it every pass would eat the loop. Match it to the rate
 * you actually animate at: for smooth 30fps animation an interval of 15-20ms
 * beats 30ms, because a refresh period close to the update period beats
 * against it and shows up as judder.
 */
class PropLedRefresh {
	Cooldown m_gate;
	uint16_t m_intervalMs;
	bool m_begun;

	void refresh();

public:
	explicit PropLedRefresh(uint16_t intervalMs = 30);

	void setInterval(uint16_t intervalMs) { m_intervalMs = intervalMs; }
	uint16_t interval() const { return m_intervalMs; }

	/** Register as an end-of-loop hook on `node`. */
	void attach(PropNode &node);
};
