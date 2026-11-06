#pragma once
#include <Arduino.h>

#include <type_traits>

#include "PropRename.h"

/**
 * Incremental JSON object serializer.
 *
 * Devices describe their payload by name and never touch JSON syntax:
 *
 *      w.set("angle", 123.4f);
 *      w.set("magnet", "ok");
 *
 * There is no field limit -- fields are written straight into the output
 * buffer as they are set, so nothing is stored. The only constraint is the
 * buffer, and overflow is tracked rather than silently truncating: a writer
 * that overflowed refuses to finish, so a partial payload can never reach the
 * broker.
 *
 * Every payload is a JSON object, including single-field ones. A bare scalar
 * would be smaller but it cannot grow a second field later without breaking
 * every subscriber.
 */
class PropWriter {
public:
	static const uint8_t MaxDepth = 4;

private:
	char *m_buf;
	size_t m_cap;
	size_t m_len;
	const PropRename *m_rename;
	bool m_overflow;
	uint8_t m_depth;
	bool m_needComma[MaxDepth];
	bool m_finished;

	void raw(char c);
	void raw(const char *s);
	void quoted(const char *s);
	void key(const char *name);

	PropWriter &setSigned(const char *name, long long value);
	PropWriter &setUnsigned(const char *name, unsigned long long value);

public:
	/**
	 * `rename` may be null. The opening brace is written immediately, so a
	 * writer is always a valid (if empty) object.
	 */
	PropWriter(char *buf, size_t cap, const PropRename *rename = nullptr);

	/**
	 * Any integer type, at any width.
	 *
	 * One template rather than overloads per width, because int32_t is `int`
	 * on the host and `long` on Xtensa -- so a fixed set of overloads is
	 * either ambiguous on one target or a redeclaration on the other. bool is
	 * excluded so it still reaches the bool overload and emits true/false.
	 */
	template <typename T>
	typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value,
	                        PropWriter &>::type
	set(const char *name, T value) {
		if (std::is_signed<T>::value) {
			return setSigned(name, (long long)value);
		}
		return setUnsigned(name, (unsigned long long)value);
	}

	PropWriter &set(const char *name, bool value);
	PropWriter &set(const char *name, const char *value);
	/** Trailing zeros are trimmed; `decimals` is the maximum, not the exact count. */
	PropWriter &set(const char *name, float value, uint8_t decimals = 3);

	/** Open a nested object. Must be matched by endObject(). */
	PropWriter &beginObject(const char *name);
	PropWriter &endObject();

	bool overflowed() const { return m_overflow; }

	/**
	 * Close all open objects and terminate the buffer. Returns the payload
	 * length, or 0 if the writer overflowed or the object nesting is unbalanced.
	 * Idempotent.
	 */
	size_t finish();

	const char *payload() const { return m_buf; }
};
