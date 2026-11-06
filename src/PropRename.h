#pragma once
#include <Arduino.h>
#include <vector>

/**
 * Per-instance field name overrides.
 *
 * A device always refers to its fields by its own internal names -- the AS5600
 * dial writes "angle" whether or not anybody renamed it. The rename table is
 * consulted on the way to and from the wire, so two instances of the same
 * hardware can publish different field names without the device class knowing
 * anything about it.
 *
 * Usually empty. Lookup is a short linear scan, which is faster than anything
 * cleverer at these sizes.
 */
class PropRename {
	struct Entry {
		const char *from;
		const char *to;
	};
	std::vector<Entry> m_entries;

public:
	/** Publish/accept `from` under the name `to` for this instance. */
	void add(const char *from, const char *to) { m_entries.push_back({from, to}); }

	bool empty() const { return m_entries.empty(); }

	/** Translate an internal field name to its on-the-wire name. */
	const char *wire(const char *internal) const {
		for (auto &e : m_entries) {
			if (!strcmp(e.from, internal)) {
				return e.to;
			}
		}
		return internal;
	}
};
