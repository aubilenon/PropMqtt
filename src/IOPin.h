#pragma once
#include "Adafruit_MCP23017.h"

/**
 * A digital pin that may be a native GPIO or a pin on an MCP23017 expander.
 *
 * The int constructor is deliberately not explicit, so a plain pin number
 * works anywhere an IOPin is wanted:
 *
 *      PropDigitalInput door("door", 4);              // native GPIO 4
 *      PropDigitalInput latch("latch", IOPin(mcp, 3)); // expander pin 3
 *
 * Carried over from libTrivium unchanged apart from comments.
 */
class IOPin {
	Adafruit_MCP23017 *m_mcp;
	int m_pin;

public:
	IOPin(int pin);
	IOPin(Adafruit_MCP23017 &mcp, int pin);

	void pinMode(int mode);
	int digitalRead();
	void digitalWrite(bool value);

	/** True if this pin lives on an expander rather than the ESP32 itself. */
	bool isExpander() const { return m_mcp != nullptr; }
	int pin() const { return m_pin; }
};
