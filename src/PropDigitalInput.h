#pragma once
#include <Arduino.h>

#include "Cooldown.h"
#include "IOPin.h"
#include "PropDevice.h"
#include "PropInputMode.h"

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
	IOPin m_pin;
	PropInputMode m_mode;
	uint16_t m_debounceMs;
	int8_t m_state;  // -1 until the first read
	Cooldown m_debounce;

	int read();

public:
	/** `pin` accepts a bare GPIO number or IOPin(mcp, n) for an expander. */
	PropDigitalInput(const char *path, IOPin pin, PropInputMode mode = PropPullUpInverted,
	                 uint16_t debounceMs = 25);

	virtual void begin();
	virtual void loop();
	virtual void writeState(PropWriter &writer);

	/** Current debounced state, or -1 if not yet read. */
	int state() const { return m_state; }
};
