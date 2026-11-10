#pragma once
#include <Adafruit_MCP3008.h>

/**
 * An analog pin that may be a native ADC channel or a channel on an MCP3008
 * 8-channel SPI ADC.
 *
 * Carried over from libTrivium. Call the ADC's own begin() in the sketch; this
 * class only configures native pins.
 *
 * Nothing in PropMqtt uses this yet, so the linker drops it unless a sketch
 * references it -- including the MCP3008 library along with it.
 */
class AnalogPin {
	Adafruit_MCP3008 *m_adc;
	int m_pin;

public:
	AnalogPin(int pin);
	AnalogPin(Adafruit_MCP3008 &adc, int pin);

	void begin();

	int analogRead();
	/** Reading scaled to 0.0 - 1.0, so calibration is resolution-independent. */
	float analogReadFloat();

	int getMaxValue();

	bool isExpander() const { return m_adc != nullptr; }
	int pin() const { return m_pin; }
};
