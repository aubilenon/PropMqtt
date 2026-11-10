#include "PropLedSegment.h"

#include <FastLED.h>

#include "PropNode.h"

/** Parse "#rrggbb" or "rrggbb". Returns false if it isn't six hex digits. */
static bool parseHexColor(const char *s, uint8_t &r, uint8_t &g, uint8_t &b) {
	if (!s) {
		return false;
	}
	if (*s == '#') {
		s++;
	}
	if (strlen(s) != 6) {
		return false;
	}
	for (int i = 0; i < 6; i++) {
		if (!isxdigit((unsigned char)s[i])) {
			return false;
		}
	}
	long value = strtol(s, nullptr, 16);
	r = (value >> 16) & 0xFF;
	g = (value >> 8) & 0xFF;
	b = value & 0xFF;
	return true;
}

PropLedSegment::PropLedSegment(const char *path, CRGB *leds, uint16_t count)
	: PropDevice(path),
	  m_leds(leds),
	  m_count(count),
	  m_r(0),
	  m_g(0),
	  m_b(0),
	  m_dirty(false),
	  m_applied(false) {
	// An output's state is whatever its controller last sent, so echoing it
	// back is noise. Turn it on with setStatePublishing(true) if you want the
	// broker to retain the strip's colour across a backend restart.
	setStatePublishing(false);
}

void PropLedSegment::begin() {
	// A rainbow at boot, as BrainiumFastLeds does: it proves the data line,
	// the pixel order and the segment bounds before any message arrives. The
	// first command overwrites it.
	fill_rainbow(m_leds, m_count, 0, m_count ? 255 / m_count : 0);
	m_dirty = true;
	Serial.printf("[%s] %u leds\n", path(), m_count);
}

void PropLedSegment::subscribe() {
	if (!node()) {
		return;
	}
	// Commands arrive on the device's own topic, not a "/set" subtopic. That
	// is safe here only because an output does not publish state: a device
	// that both published to and subscribed to one topic would hear its own
	// echo. setColor() ignores a no-op change, so even if state publishing is
	// switched on the echo dies after one round trip instead of looping.
	node()->subscribeCommand(*this, nullptr, [this](PropReader &r) {
		uint8_t red = m_r, green = m_g, blue = m_b;
		if (r.has("color")) {
			// "color" takes either a string ("#ff8000" / "ff8000") or a plain
			// integer (0xff8000 == 16744192). Numbers avoid a formatting step
			// on the sending side; strings are readable from a shell.
			const char *hex = r.getString("color", nullptr);
			if (hex) {
				if (!parseHexColor(hex, red, green, blue)) {
					Serial.printf("[%s] bad color \"%s\"\n", path(), hex);
					return;
				}
			} else {
				int32_t packed = r.getInt("color", -1);
				if (packed < 0 || packed > 0xFFFFFF) {
					Serial.printf("[%s] color out of range: %ld\n", path(), (long)packed);
					return;
				}
				red = (packed >> 16) & 0xFF;
				green = (packed >> 8) & 0xFF;
				blue = packed & 0xFF;
			}
		} else {
			// Absent means unchanged, so a message can nudge one channel.
			red = (uint8_t)constrain(r.getInt("r", red), 0, 255);
			green = (uint8_t)constrain(r.getInt("g", green), 0, 255);
			blue = (uint8_t)constrain(r.getInt("b", blue), 0, 255);
		}
		setColor(red, green, blue);
	});
}

void PropLedSegment::setColor(uint8_t r, uint8_t g, uint8_t b) {
	// The first call always applies, because until then the strip is showing
	// the boot rainbow rather than m_r/m_g/m_b -- so an opening command of
	// black has real work to do.
	if (m_applied && r == m_r && g == m_g && b == m_b) {
		return;
	}
	m_r = r;
	m_g = g;
	m_b = b;
	m_applied = true;
	applyColor();
	m_dirty = true;
	publishState();
}

void PropLedSegment::applyColor() {
	CRGB colour(m_r, m_g, m_b);
	for (uint16_t i = 0; i < m_count; i++) {
		m_leds[i] = colour;
	}
}

void PropLedSegment::loop() {
	// show() is deferred to loop() rather than done in the message handler, so
	// several segments changed by messages in the same batch cost one pass of
	// the strip each rather than blocking inside the MQTT callback.
	if (m_dirty) {
		m_dirty = false;
		FastLED.show();
	}
}

void PropLedSegment::writeState(PropWriter &writer) {
	writer.set("r", (int32_t)m_r);
	writer.set("g", (int32_t)m_g);
	writer.set("b", (int32_t)m_b);
}
