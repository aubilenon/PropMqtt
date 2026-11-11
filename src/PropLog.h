#pragma once
#include <Arduino.h>

/**
 * Serial logging with two volumes, switched at runtime from the keyboard.
 *
 * Quiet by default: startup, sensor events, warnings and errors. That is what
 * a prop sitting in a room should produce -- enough that plugging in a cable
 * tells you whether anything is happening, and no more.
 *
 * Press any key for the running commentary: inbound traffic, a periodic view
 * of loop and message rates, anything else a device wants to say. Escape
 * returns to quiet.
 *
 * Two different write paths, deliberately:
 *
 *   event()   always prints, and blocks if it must. Rare and important.
 *   detail()  verbose only, and is *dropped* rather than allowed to block.
 *
 * That second rule matters more than it looks. Serial.write blocks once the
 * TX buffer fills, so chatty logging turns into loop latency -- and the
 * symptom surfaces as sluggish message handling, which sends you hunting in
 * entirely the wrong place. Diagnostics must never be able to do that, so
 * when the buffer backs up the output is discarded and counted instead.
 */
class PropLog {
	static bool s_verbose;
	static uint32_t s_dropped;

public:
	static bool verbose() { return s_verbose; }
	static void setVerbose(bool on);

	/** Read any pending keystrokes. Called once per pass by PropNode. */
	static void poll();

	/** Always printed. For startup, sensor events, warnings, errors. */
	static void event(const char *format, ...) __attribute__((format(printf, 1, 2)));

	/** Verbose only. Dropped if the serial buffer is backing up. */
	static void detail(const char *format, ...) __attribute__((format(printf, 1, 2)));

	/**
	 * A single character, verbose only, never blocking. For marking something
	 * that happens too often to deserve a line -- one per inbound message
	 * shows both that traffic is arriving and roughly how it is spaced, for a
	 * twentieth of the bytes.
	 */
	static void mark(char c);

	/** How much detail output has been discarded to avoid blocking. */
	static uint32_t dropped() { return s_dropped; }
};
