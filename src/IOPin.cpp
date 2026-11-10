#include "IOPin.h"

#include <Arduino.h>

IOPin::IOPin(int pin) : m_mcp(nullptr), m_pin(pin) {}

IOPin::IOPin(Adafruit_MCP23017 &mcp, int pin) : m_mcp(&mcp), m_pin(pin) {}

void IOPin::pinMode(int mode) {
	if (m_mcp) {
		m_mcp->pinMode(m_pin, mode);
	} else {
		::pinMode(m_pin, mode);
	}
}

int IOPin::digitalRead() {
	return m_mcp ? m_mcp->digitalRead(m_pin) : ::digitalRead(m_pin);
}

void IOPin::digitalWrite(bool value) {
	if (m_mcp) {
		m_mcp->digitalWrite(m_pin, value);
	} else {
		::digitalWrite(m_pin, value);
	}
}
