#include "PropLedRefresh.h"

#include <FastLED.h>

#include "PropNode.h"

PropLedRefresh::PropLedRefresh() : m_intervalMs(30), m_attached(false), m_begun(false) {}

PropLedRefresh &PropLedRefresh::instance() {
	// Function-local static: constructed on first use, so there is no
	// dependence on static initialization order between translation units.
	static PropLedRefresh refresh;
	return refresh;
}

void PropLedRefresh::ensureAttached(PropNode &node) {
	PropLedRefresh &refresh = instance();
	if (refresh.m_attached) {
		return;
	}
	refresh.m_attached = true;
	node.onLoopEnd([&refresh]() { refresh.refresh(); });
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
