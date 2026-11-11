#include "PropDigitalInput.h"

#include "PropLog.h"

PropDigitalInput::PropDigitalInput(const char *path, IOPin pin, PropInputMode mode,
                                   uint16_t debounceMs)
	: PropDevice(path), m_pin(pin), m_mode(mode), m_debounceMs(debounceMs), m_state(-1) {}

void PropDigitalInput::begin() {
	m_pin.pinMode(propModeUsesPullUp(m_mode) ? INPUT_PULLUP : INPUT);
	m_debounce.begin();
	m_state = read();
	PropLog::event("[%s] %s pin %d, initial state %d\n", path(),
	               m_pin.isExpander() ? "expander" : "gpio", m_pin.pin(), m_state);
}

int PropDigitalInput::read() {
	int raw = m_pin.digitalRead() ? 1 : 0;
	if (propModeInverts(m_mode)) {
		raw = !raw;
	}
	return raw;
}

void PropDigitalInput::loop() {
	// ready() is called unconditionally so the gate's anchor stays fresh even
	// if this input goes untouched for months.
	bool ready = m_debounce.ready();
	int value = read();
	if (value == m_state || !ready) {
		return;
	}
	m_state = value;
	m_debounce.start(m_debounceMs);
	publishState();  // logs to serial even with no broker
}

void PropDigitalInput::writeState(PropWriter &writer) {
	writer.set("state", (int32_t)(m_state < 0 ? 0 : m_state));
}
