#pragma once
#include <Arduino.h>

#include "Cooldown.h"
#include "PropDevice.h"

/**
 * A single debounced digital input -- a button, a reed switch, a microswitch.
 *
 * One input per topic, rather than a bank of pins in one message. That is the
 * MQTT convention (one topic per thing that has a state), it is what Home
 * Assistant discovery expects, and it means adding a switch to a prop does not
 * change the payload shape of the switches already there.
 *
 * Publishes {"state":0|1} retained, so a subscriber always knows the current
 * position without asking.
 */
class PropDigitalInput : public PropDevice {
public:
	enum Mode {
		/** INPUT_PULLUP, closed-to-ground reads as 1. The usual wiring. */
		PullUpInverted,
		/** INPUT_PULLUP, raw level reported as-is. */
		PullUp,
		/** Plain INPUT, raw level reported as-is. Needs an external pulldown. */
		Plain,
		/** Plain INPUT, inverted. */
		PlainInverted,
	};

private:
	uint8_t m_pin;
	Mode m_mode;
	uint16_t m_debounceMs;
	int8_t m_state;  // -1 until the first read
	Cooldown m_debounce;

	int read() const;

public:
	PropDigitalInput(const char *path, uint8_t pin, Mode mode = PullUpInverted,
	                 uint16_t debounceMs = 25);

	virtual void begin();
	virtual void loop();
	virtual void writeState(PropWriter &writer);

	/** Current debounced state, or -1 if not yet read. */
	int state() const { return m_state; }
};
