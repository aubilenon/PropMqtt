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

	int32_t getInt(const char *name, int32_t dflt = 0) const {
		JsonVariantConst f = m_v[wire(name)];
		return f.isNull() ? dflt : f.as<int32_t>();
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
