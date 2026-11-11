#include "PropNWaySwitch.h"

#include "PropLog.h"

// How long an invalid reading has to persist before it is worth mentioning on
// serial. Far longer than any physical rotation, so normal use stays quiet.
static const uint32_t ComplainAfterMs = 1000;

PropNWaySwitch::PropNWaySwitch(const char *path, uint8_t count, IOPin *pins,
                               PropInputMode mode, uint16_t debounceMs)
	: PropDevice(path),
	  m_count(count),
	  m_pins(pins),
	  m_mode(mode),
	  m_debounceMs(debounceMs),
	  m_position(-1),
	  m_candidate(-1),
	  m_hasPosition(false),
	  m_wasInvalid(false) {}

void PropNWaySwitch::begin() {
	int pinMode = propModeUsesPullUp(m_mode) ? INPUT_PULLUP : INPUT;
	for (uint8_t i = 0; i < m_count; i++) {
		m_pins[i].pinMode(pinMode);
	}
	m_complain.begin();

	// Adopt the current position immediately if the switch is already sitting
	// somewhere valid, so a prop that boots mid-game knows where it is.
	m_candidate = readActiveIndex();
	if (m_candidate >= 0) {
		m_position = m_candidate;
		m_hasPosition = true;
		PropLog::event("[%s] %u-way switch at position %d\n", path(), m_count, m_position);
	} else {
		PropLog::event("[%s] %u-way switch: no valid position at boot\n", path(), m_count);
	}
}

int PropNWaySwitch::readActiveIndex() {
	bool invert = propModeInverts(m_mode);
	int found = -1;
	for (uint8_t i = 0; i < m_count; i++) {
		bool active = m_pins[i].digitalRead() != 0;
		if (invert) {
			active = !active;
		}
		if (active) {
			if (found >= 0) {
				return -1;  // more than one contact closed
			}
			found = i;
		}
	}
	return found;  // -1 if none were closed
}

void PropNWaySwitch::loop() {
	// Called unconditionally so the gates' anchors stay fresh regardless of
	// whether anyone ever turns this switch.
	bool settled = m_settle.fired();
	bool complainReady = m_complain.ready();

	int raw = readActiveIndex();

	if (raw < 0) {
		// Not a candidate for anything. Hold the last valid position and say
		// nothing on the wire.
		if (!m_wasInvalid) {
			m_wasInvalid = true;
			m_complain.start(ComplainAfterMs);
		} else if (complainReady) {
			PropLog::event("[%s] no single contact closed for %lums -- check wiring\n", path(),
			               (unsigned long)ComplainAfterMs);
			m_complain.start(ComplainAfterMs * 10);  // then nag less often
		}
		return;
	}

	m_wasInvalid = false;

	// A new reading restarts the settle timer, so contact bounce on arrival at
	// a position does not produce a burst of publishes.
	if (raw != m_candidate) {
		m_candidate = raw;
		m_settle.arm(m_debounceMs);
		return;
	}

	if (settled && (!m_hasPosition || m_candidate != m_position)) {
		m_position = m_candidate;
		m_hasPosition = true;
		publishState();  // logs to serial even with no broker
	}
}

void PropNWaySwitch::writeState(PropWriter &writer) {
	writer.set("position", (int32_t)m_position);
}
