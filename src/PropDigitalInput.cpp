#include "PropDigitalInput.h"

PropDigitalInput::PropDigitalInput(const char *path, uint8_t pin, Mode mode,
                                   uint16_t debounceMs)
	: PropDevice(path), m_pin(pin), m_mode(mode), m_debounceMs(debounceMs), m_state(-1) {}

void PropDigitalInput::begin() {
	pinMode(m_pin, (m_mode == PullUpInverted || m_mode == PullUp) ? INPUT_PULLUP : INPUT);
	m_debounce.begin();
	m_state = read();
	Serial.printf("[%s] pin %u, initial state %d\n", path(), m_pin, m_state);
}

int PropDigitalInput::read() const {
	int raw = digitalRead(m_pin) ? 1 : 0;
	if (m_mode == PullUpInverted || m_mode == PlainInverted) {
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
	Serial.printf("[%s] %d\n", path(), m_state);
	publishState();
}

void PropDigitalInput::writeState(PropWriter &writer) {
	writer.set("state", (int32_t)(m_state < 0 ? 0 : m_state));
}
