#include "PropLog.h"

#include <stdarg.h>

bool PropLog::s_verbose = false;
uint32_t PropLog::s_dropped = 0;

// Formatting buffer. Long enough for a readable line; anything past this is
// truncated rather than allowed to grow the stack frame unboundedly.
static const size_t LineMax = 200;

// Leave this much room in the TX buffer. Below it, detail output is dropped.
static const int WriteHeadroom = 48;

void PropLog::setVerbose(bool on) {
	if (on == s_verbose) {
		return;
	}
	s_verbose = on;
	if (on) {
		event("[log] verbose on -- escape for quiet\n");
	} else {
		if (s_dropped) {
			event("[log] quiet (%lu detail writes dropped)\n", (unsigned long)s_dropped);
		} else {
			event("[log] quiet\n");
		}
	}
	s_dropped = 0;
}

void PropLog::poll() {
	while (Serial.available()) {
		int key = Serial.read();
		if (key < 0) {
			return;
		}
		// Escape quiets it; anything else turns the commentary on. Deliberately
		// permissive -- the point is that a key, any key, shows you what is
		// going on without having to remember which one.
		setVerbose(key != 0x1B);
	}
}

void PropLog::event(const char *format, ...) {
	char line[LineMax];
	va_list args;
	va_start(args, format);
	int length = vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	if (length <= 0) {
		return;
	}
	if ((size_t)length >= sizeof(line)) {
		length = sizeof(line) - 1;
	}
	Serial.write((const uint8_t *)line, length);
}

void PropLog::detail(const char *format, ...) {
	if (!s_verbose) {
		return;
	}
	char line[LineMax];
	va_list args;
	va_start(args, format);
	int length = vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	if (length <= 0) {
		return;
	}
	if ((size_t)length >= sizeof(line)) {
		length = sizeof(line) - 1;
	}
	if (Serial.availableForWrite() < length + WriteHeadroom) {
		s_dropped++;
		return;
	}
	Serial.write((const uint8_t *)line, length);
}

void PropLog::mark(char c) {
	if (!s_verbose) {
		return;
	}
	if (Serial.availableForWrite() < WriteHeadroom) {
		s_dropped++;
		return;
	}
	Serial.write(c);
}
