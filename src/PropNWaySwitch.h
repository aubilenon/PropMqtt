#pragma once
#include <Arduino.h>

#include "Cooldown.h"
#include "IOPin.h"
#include "PropDevice.h"
#include "PropInputMode.h"

/**
 * A rotary selector or any other switch where exactly one of N contacts is
 * active at a time. Publishes {"position":0..N-1}.
 *
 * Invalid readings -- no contact active, or more than one -- are never
 * published. They are a sampling artifact rather than game state: the pins are
 * read sequentially (more so on an I2C expander), so a switch that physically
 * changes contacts cleanly will still be observed mid-transition. The last
 * valid position is held through the whole rotation, so a subscriber never
 * sees a value it has to filter out.
 *
 * A consequence worth knowing: until the first valid reading there is no
 * position to report, so the device publishes nothing at all rather than
 * inventing one. If the switch is unwired the retained topic simply never
 * appears, and a persistent invalid reading is reported on serial.
 */
class PropNWaySwitch : public PropDevice {
	uint8_t m_count;
	IOPin *m_pins;
	PropInputMode m_mode;
	uint16_t m_debounceMs;

	int8_t m_position;   // last published, -1 if none yet
	int8_t m_candidate;  // last raw reading, -1 if invalid
	bool m_hasPosition;
	OneShot m_settle;
	Cooldown m_complain;
	bool m_wasInvalid;

	/** Index of the single active pin, or -1 if zero or several are active. */
	int readActiveIndex();

public:
	/**
	 * `pins` must remain valid for the life of the device -- it is not copied.
	 * A static array in the sketch is the intended usage.
	 */
	PropNWaySwitch(const char *path, uint8_t count, IOPin *pins,
	               PropInputMode mode = PropPullUpInverted, uint16_t debounceMs = 25);

	virtual void begin();
	virtual void loop();
	virtual void writeState(PropWriter &writer);
	virtual bool hasState() const { return m_hasPosition; }

	/** Current position, or -1 if no valid reading has happened yet. */
	int position() const { return m_hasPosition ? m_position : -1; }
	uint8_t count() const { return m_count; }
};
