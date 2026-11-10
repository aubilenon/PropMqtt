#include "AnalogPin.h"

#include <Arduino.h>

AnalogPin::AnalogPin(int pin) : m_adc(nullptr), m_pin(pin) {}

AnalogPin::AnalogPin(Adafruit_MCP3008 &adc, int pin) : m_adc(&adc), m_pin(pin) {}

void AnalogPin::begin() {
	if (!m_adc) {
		::pinMode(m_pin, INPUT);
	}
}

int AnalogPin::analogRead() {
	return m_adc ? m_adc->readADC(m_pin) : ::analogRead(m_pin);
}

int AnalogPin::getMaxValue() {
	if (m_adc) {
		return 1023;  // MCP3008 is 10-bit
	}
#ifdef ESP32
	return 4095;  // 12-bit by default
#else
	return 1023;
#endif
}

float AnalogPin::analogReadFloat() {
	return float(analogRead()) / getMaxValue();
}
