#include "PropDevice.h"

#include "PropNode.h"

PropWriter PropDevice::beginPublish(const char *subtopic) {
	m_pending = subtopic;
	if (!m_node) {
		// Not added to a node. Hand back a writer over a tiny throwaway buffer
		// so callers do not have to null-check; endPublish() will drop it.
		static char orphan[2];
		return PropWriter(orphan, sizeof(orphan), nullptr);
	}
	return m_node->beginPublish(*this, subtopic);
}

void PropDevice::endPublish(PropWriter &writer, bool retained) {
	if (!m_node) {
		return;
	}
	m_node->endPublish(writer, *this, m_pending, retained);
	m_pending = nullptr;
}

void PropDevice::publishState() {
	if (!m_publishesState || !hasState()) {
		return;
	}
	PropWriter writer = beginPublish(nullptr);
	writeState(writer);
	endPublish(writer, /*retained*/ true);
}
