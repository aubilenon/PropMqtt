#pragma once
#include <Arduino.h>

#include "Cooldown.h"

class PropNode;

/**
 * Pushes the FastLED buffer to the strip once per loop, on a cooldown.
 *
 * A singleton, because FastLED.show() is itself global: it refreshes every
 * registered controller, so a second caller would mean a second full pass over
 * the strip for no benefit. Devices that write pixels register it themselves
 * -- PropLedSegment does this in begin() -- so a sketch normally never names
 * this class at all.
 *
 * It refreshes unconditionally rather than tracking whether anything changed.
 * That costs a little time and buys back two real behaviours: a strip
 * unplugged and plugged back in lights up again on its own, and a glitch on
 * the data line heals on the next refresh instead of leaving the strip stuck
 * dark until something happens to send a new colour.
 *
 * The cooldown exists because show() blocks for roughly 30us per LED, so on a
 * long strip calling it every pass would eat the loop. Match it to the rate
 * you actually animate at:
 *
 *      PropLedRefresh::instance().setInterval(15);
 *
 * For smooth 30fps animation 15-20ms beats the 30ms default, because a refresh
 * period close to the update period beats against it and shows up as judder.
 */
class PropLedRefresh {
	Cooldown m_gate;
	uint16_t m_intervalMs;
	bool m_attached;
	bool m_begun;

	PropLedRefresh();
	PropLedRefresh(const PropLedRefresh &) = delete;
	PropLedRefresh &operator=(const PropLedRefresh &) = delete;

	void refresh();

public:
	static PropLedRefresh &instance();

	/**
	 * Register the refresh as an end-of-loop hook on `node`. Idempotent --
	 * every FastLED-using device calls this, and only the first one does
	 * anything.
	 */
	static void ensureAttached(PropNode &node);

	void setInterval(uint16_t intervalMs) { m_intervalMs = intervalMs; }
	uint16_t interval() const { return m_intervalMs; }
	bool attached() const { return m_attached; }
};
