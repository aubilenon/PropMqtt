#pragma once
#include <Adafruit_MCP23X17.h>

/**
 * Thin shim over Adafruit_MCP23X17 that takes an address the way the older
 * library did -- begin(0) through begin(7) rather than begin_I2C(0x20..0x27).
 *
 * Carried over from libTrivium so expander addresses read the same way in
 * sketches for both libraries.
 */
class Adafruit_MCP23017 : public Adafruit_MCP23X17 {
public:
	inline bool begin(int address) { return begin_I2C(address | 0x20); }
};
