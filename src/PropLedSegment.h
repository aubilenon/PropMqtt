#pragma once
#include <Arduino.h>

#include "PropDevice.h"

struct CRGB;

/**
 * A run of LEDs on a FastLED strip, settable to a single colour.
 *
 * Segments are defined in the sketch by slicing the strip, the same way
 * libTrivium's BrainiumFastLeds does it -- one device per segment, each with
 * its own topic:
 *
 *      CRGB leds[60];
 *      PropLedSegment top("top",    &leds[0],  20);
 *      PropLedSegment middle("mid", &leds[20], 20);
 *      PropLedSegment bottom("bot", &leds[40], 20);
 *
 * The sketch owns FastLED setup (FastLED.addLeds<...>()); this class owns the
 * pixels in its range and registers the shared PropLedRefresh that pushes the
 * buffer out, so there is nothing else to wire up.
 *
 * Commands arrive on the segment's own topic -- "seg1", not "seg1/set" --
 * since an output publishes no state for them to collide with. Three forms:
 *
 *      {"r":255,"g":128,"b":0}
 *      {"color":"#ff8000"}
 *      {"color":16744192}
 *
 * Absent fields mean unchanged, so {"g":128} nudges one channel.
 *
 * This device publishes no state, and shouldn't. Retention is the publisher's
 * call, made per message: a controller that wants the colour to survive a
 * reboot publishes with the retain flag, and one that wants it ephemeral
 * doesn't. A device that echoed its own state back would override that
 * decision from two layers away -- and since commands arrive on this same
 * topic, the retained echo would be replayed to the strip as a command on
 * every reconnect, quietly making an ephemeral colour permanent.
 *
 * (setStatePublishing(true) is inherited and would technically work. Don't.)
 */
class PropLedSegment : public PropDevice {
	CRGB *m_leds;
	uint16_t m_count;
	uint8_t m_r, m_g, m_b;
	bool m_applied;  // false until the first colour command lands

	void applyColor();

public:
	/** `leds` points at the first pixel of this segment and is not copied. */
	PropLedSegment(const char *path, CRGB *leds, uint16_t count);

	virtual void begin();
	virtual void subscribe();
	virtual void writeState(PropWriter &writer);

	/** Set from code. Publishes the new state. */
	void setColor(uint8_t r, uint8_t g, uint8_t b);

	uint16_t count() const { return m_count; }
};
