#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#include "PropRename.h"

/**
 * A cursor over a received JSON object.
 *
 * Wraps a parsed document owned by the node, so there is no per-message
 * allocation and no field-count limit. Nested objects are reachable, which is
 * what lets one atomic message carry parameters for several animation layers.
 *
 * Patch semantics: a field that is absent means "leave this alone", not
 * "reset it". Devices should check has() (or supply a default) rather than
 * assuming every field is present on every message.
 */
class PropReader {
	JsonVariantConst m_v;
	const PropRename *m_rename;

	const char *wire(const char *internal) const {
		return m_rename ? m_rename->wire(internal) : internal;
	}

public:
	PropReader(JsonVariantConst v = JsonVariantConst(), const PropRename *rename = nullptr)
		: m_v(v), m_rename(rename) {}

	/** False if this cursor does not point at anything (e.g. a missing object). */
	bool valid() const { return !m_v.isNull(); }
	explicit operator bool() const { return valid(); }

	bool has(const char *name) const { return !m_v[wire(name)].isNull(); }

	/**
	 * A 32-bit integer. Out-of-range values wrap like a C++ cast
	 * (3000000000 reads as -1294967296) rather than reading as 0, which is
	 * what ArduinoJson's as<int32_t>() would do. Fractions truncate toward
	 * zero. Use getInt64() for anything that can legitimately exceed 2^31,
	 * such as a millisecond clock.
	 */
	int32_t getInt(const char *name, int32_t dflt = 0) const {
		JsonVariantConst f = m_v[wire(name)];
		// Go through int64 so the narrowing is ours (defined, modular) and a
		// floating-point value is range-checked by ArduinoJson, avoiding the
		// undefined behavior of an out-of-range double -> int32 conversion.
		return f.isNull() ? dflt : (int32_t)f.as<int64_t>();
	}
	/**
	 * An unsigned 32-bit integer, wrapping like a C++ cast, the same as
	 * getInt(): -1 reads as 4294967295 and 4294967296 reads as 0. Good for a
	 * wrapping 32-bit tick counter compared with (uint32_t)(now - then); use
	 * getInt64() when the value must stay exact past 2^32.
	 */
	uint32_t getUint(const char *name, uint32_t dflt = 0) const {
		JsonVariantConst f = m_v[wire(name)];
		return f.isNull() ? dflt : (uint32_t)f.as<int64_t>();
	}
	/**
	 * A 64-bit integer. Exact for any integer the JSON carries that fits in
	 * int64; fractions truncate toward zero. Values outside the int64 range
	 * read as 0.
	 */
	int64_t getInt64(const char *name, int64_t dflt = 0) const {
		JsonVariantConst f = m_v[wire(name)];
		return f.isNull() ? dflt : f.as<int64_t>();
	}
	float getFloat(const char *name, float dflt = 0.0f) const {
		JsonVariantConst f = m_v[wire(name)];
		return f.isNull() ? dflt : f.as<float>();
	}
	bool getBool(const char *name, bool dflt = false) const {
		JsonVariantConst f = m_v[wire(name)];
		return f.isNull() ? dflt : f.as<bool>();
	}
	const char *getString(const char *name, const char *dflt = "") const {
		JsonVariantConst f = m_v[wire(name)];
		const char *s = f.as<const char *>();
		return s ? s : dflt;
	}

	/**
	 * A MessagePack binary field (bin 8/16/32), e.g. a frame of raw RGB bytes.
	 * Returns nullptr and sets `size` to 0 if the field is absent or is not
	 * binary; JSON has no binary type, so a JSON payload always gets nullptr.
	 *
	 * The bytes live in the inbound document and are only valid for the
	 * duration of the handler: copy them out, don't keep the pointer.
	 */
	const uint8_t *getBinary(const char *name, size_t &size) const {
		JsonVariantConst f = m_v[wire(name)];
		if (f.is<MsgPackBinary>()) {
			MsgPackBinary bin = f.as<MsgPackBinary>();
			if (bin.data()) {
				size = bin.size();
				return static_cast<const uint8_t *>(bin.data());
			}
		}
		size = 0;
		return nullptr;
	}

	/** A nested object. Returns an invalid reader if absent or not an object. */
	PropReader object(const char *name) const {
		JsonVariantConst f = m_v[wire(name)];
		if (!f.is<JsonObjectConst>()) {
			return PropReader();
		}
		// Renames are per-device and apply at the top level only; nested keys
		// are structural, so the sub-cursor carries no rename table.
		return PropReader(f, nullptr);
	}

	/**
	 * Visit each field actually present, in wire order.
	 *
	 * This is the right way to fan a patch out to animation layers: work is
	 * proportional to what the sender changed, not to how many layers exist,
	 * and an unrecognized key is visible rather than silently ignored.
	 *
	 *      r.forEach([&](const char *name, PropReader sub) {
	 *          Layer *l = findLayer(name);
	 *          if (l) l->apply(sub);
	 *          else Serial.printf("unknown layer: %s\n", name);
	 *      });
	 */
	template <typename F>
	void forEach(F fn) const {
		JsonObjectConst obj = m_v.as<JsonObjectConst>();
		if (obj.isNull()) {
			return;
		}
		for (JsonPairConst kv : obj) {
			fn(kv.key().c_str(), PropReader(kv.value(), nullptr));
		}
	}
};
