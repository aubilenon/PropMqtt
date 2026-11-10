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
 * pixels in its range and calls FastLED.show() when they change.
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
 * State publishing is off by default: whatever commands the strip already
 * knows what colour it set. setStatePublishing(true) turns it on if you want
 * the broker to retain it -- but note the device subscribes to that same
 * topic, so it will then hear its own echo once (harmlessly, since repeating
 * a colour is a no-op).
 */
class PropLedSegment : public PropDevice {
	CRGB *m_leds;
	uint16_t m_count;
	uint8_t m_r, m_g, m_b;
	bool m_dirty;
	bool m_applied;  // false until the first colour command lands

	void applyColor();

public:
	/** `leds` points at the first pixel of this segment and is not copied. */
	PropLedSegment(const char *path, CRGB *leds, uint16_t count);

	virtual void begin();
	virtual void loop();
	virtual void subscribe();
	virtual void writeState(PropWriter &writer);

	/** Set from code. Publishes the new state. */
	void setColor(uint8_t r, uint8_t g, uint8_t b);

	uint16_t count() const { return m_count; }
};
