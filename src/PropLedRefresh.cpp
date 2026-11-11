#include "PropLedRefresh.h"

#include <FastLED.h>

#include "PropNode.h"

PropLedRefresh::PropLedRefresh(uint16_t intervalMs)
	: m_intervalMs(intervalMs), m_begun(false) {}

void PropLedRefresh::attach(PropNode &node) {
	node.onLoopEnd([this]() { refresh(); });
}

void PropLedRefresh::refresh() {
	if (!m_begun) {
		m_gate.begin();
		m_begun = true;
	}
	// ready() is called unconditionally, so the gate's anchor never goes stale
	// no matter how long the prop sits idle.
	if (m_gate.ready()) {
		m_gate.start(m_intervalMs);
		FastLED.show();
	}
}
