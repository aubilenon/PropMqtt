#pragma once
#include <Arduino.h>

#include "PropReader.h"
#include "PropRename.h"
#include "PropWriter.h"

class PropNode;

/**
 * A piece of hardware attached to a node.
 *
 * A device owns a topic *namespace*, not a single topic:
 *
 *      <base>/<path>            retained, the device's current state
 *      <base>/<path>/<command>  commands the device accepts
 *
 * so a device that takes several different commands needs no special casing.
 *
 * Subclasses override writeState() to describe their state by field name and
 * never deal with JSON syntax, topic composition, or the rename table.
 */
class PropDevice {
	friend class PropNode;

	const char *m_path;
	PropRename m_rename;
	PropNode *m_node;
	bool m_publishesState;
	// Which sub-topic the in-flight beginPublish() is targeting. A device
	// publishes one message at a time, so a single slot is enough.
	const char *m_pending;

protected:
	PropNode *node() { return m_node; }

	/**
	 * Start a publish. Pass nullptr for the device's state topic, or a command
	 * name for a sub-topic. Must be matched by endPublish().
	 */
	PropWriter beginPublish(const char *subtopic = nullptr);
	void endPublish(PropWriter &writer, bool retained);

public:
	explicit PropDevice(const char *path)
		: m_path(path), m_node(nullptr), m_publishesState(true), m_pending(nullptr) {}
	virtual ~PropDevice() {}

	const char *path() const { return m_path; }
	const PropRename &rename() const { return m_rename; }

	/** Publish this device's field `from` under the name `to`. */
	void rename(const char *from, const char *to) { m_rename.add(from, to); }

	/** Hardware setup. The link may not be up yet; do not publish here. */
	virtual void begin() {}

	/** Called every pass. Read hardware, publish on meaningful change. */
	virtual void loop() {}

	/**
	 * Describe current state by field name. Called for the retained state
	 * topic, on every reconnect, so it must be safe to call at any time and
	 * must not depend on anything having changed.
	 */
	virtual void writeState(PropWriter &writer) { (void)writer; }

	/** Register command handlers. Optional; output-only devices skip it. */
	virtual void subscribe() {}

	/**
	 * False if the device has nothing meaningful to report yet -- an N-way
	 * switch that has never seen a single contact closed, say. Such a device
	 * publishes nothing rather than inventing a placeholder, so its retained
	 * topic simply does not exist until it has real state.
	 */
	virtual bool hasState() const { return true; }

	/**
	 * Whether this device publishes a retained state topic at all.
	 *
	 * On for inputs, where the broker holding current state is the point. Off
	 * by default for outputs, where whatever commands the device already knows
	 * what it set and an echo is just traffic.
	 */
	void setStatePublishing(bool enabled) { m_publishesState = enabled; }
	bool publishesState() const { return m_publishesState; }

	/** Publish the retained state topic now. Does nothing if !hasState(). */
	void publishState();
};
