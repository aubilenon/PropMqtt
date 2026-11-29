#include "PropNode.h"
#include "PropPayload.h"

#include <ArduinoOTA.h>

static const uint32_t ReconnectMinMs = 500;
static const uint32_t ReconnectMaxMs = 10000;

// Upper bound on inbound packets handled per pass. Bounded so a flood cannot
// starve the device loops, but high enough that an animation publishing one
// message per segment per frame is drained in a single pass.
static const uint8_t MaxInboundPerPass = 8;

PropNode *PropNode::s_instance = nullptr;

PropNode::PropNode(const char *name)
	: m_name(name),
	  m_build(""),
	  m_link(nullptr),
	  m_mqtt(),
	  m_host(nullptr),
	  m_port(1883),
	  m_user(nullptr),
	  m_password(nullptr),
	  m_capacity(4096),
	  m_out(nullptr),
	  m_in(nullptr),
	  m_received(0),
	  m_subscribeQos(1),
	  m_loops(0),
	  m_published(0),
	  m_lastStatusMs(0),
	  m_lastStatusReceived(0),
	  m_lastStatusPublished(0),
	  m_backoffMs(ReconnectMinMs),
	  m_wasConnected(false),
	  m_begun(false),
	  m_otaEnabled(true),
	  m_otaStarted(false),
	  m_otaPassword(nullptr) {
	// Devices sit at the root by default; board-level topics are namespaced by
	// node name so two boards never clobber each other's status or LWT.
	m_base = "";
	m_nodeBase = name ? name : "";
	s_instance = this;
}

void PropNode::setBroker(const char *host, uint16_t port) {
	m_host = host;
	m_port = port;
}

void PropNode::setCredentials(const char *user, const char *password) {
	m_user = user;
	m_password = password;
}

/** Strip leading and trailing slashes so joins can't produce "//" or "/x". */
static std::string normalizeBase(const char *base) {
	std::string s = base ? base : "";
	while (!s.empty() && s.back() == '/') {
		s.pop_back();
	}
	size_t start = s.find_first_not_of('/');
	return (start == std::string::npos) ? "" : s.substr(start);
}

void PropNode::setBaseTopic(const char *base) { m_base = normalizeBase(base); }

void PropNode::setNodeBaseTopic(const char *base) { m_nodeBase = normalizeBase(base); }

/** Append one topic level, never producing a leading, doubled or trailing '/'. */
static void appendLevel(std::string &topic, const char *part) {
	if (!part) {
		return;
	}
	while (*part == '/') {
		part++;
	}
	if (!*part) {
		return;
	}
	if (!topic.empty()) {
		topic += '/';
	}
	topic += part;
}

std::string PropNode::nodeTopic(const char *leaf) const {
	std::string topic = m_nodeBase;
	appendLevel(topic, leaf);
	return topic;
}

void PropNode::add(PropDevice &device) {
	device.m_node = this;
	m_devices.push_back(&device);
}

std::string PropNode::topicFor(const PropDevice &device, const char *subtopic) const {
	std::string topic = m_base;
	appendLevel(topic, device.path());
	appendLevel(topic, subtopic);
	return topic;
}

void PropNode::on(const std::string &topic, Handler handler, const PropRename *rename) {
	m_handlers[topic] = HandlerEntry{handler, rename};
	if (m_mqtt.connected()) {
		m_mqtt.subscribe(topic.c_str(), m_subscribeQos);
	}
	PropLog::event("[node] handler on %s\n", topic.c_str());
}

void PropNode::subscribeCommand(PropDevice &device, const char *command, Handler handler) {
	on(topicFor(device, command), handler, &device.rename());
}

void PropNode::begin() {
	if (m_begun) {
		return;
	}
	m_begun = true;

	m_out = (char *)malloc(m_capacity);
	m_in = new JsonDocument();
	if (!m_out) {
		PropLog::event("[node] FATAL: could not allocate %u byte payload buffer\n",
		               (unsigned)m_capacity);
		// Fall back to something small rather than dereferencing null.
		m_capacity = 256;
		m_out = (char *)malloc(m_capacity);
	}

	// Devices come up before the network does, and unconditionally. A prop
	// with no link or no broker configured still reads its hardware and logs,
	// which is what bench bring-up needs.
	for (auto *device : m_devices) {
		device->begin();
		device->subscribe();
	}
	m_reconnect.begin();

	if (!m_link) {
		PropLog::event("[node] no link configured -- running offline\n");
		return;
	}
	m_link->begin();

	if (!m_host) {
		PropLog::event("[node] no broker configured -- running offline\n");
		return;
	}
	m_mqtt.setClient(m_link->client());
	m_mqtt.setServer(m_host, m_port);
	m_mqtt.setCallback(mqttTrampoline);
	m_mqtt.setKeepAlive(15);
	// Topic + payload + MQTT header all share this buffer.
	if (!m_mqtt.setBufferSize(m_capacity)) {
		PropLog::event("[node] warning: MQTT buffer stuck at %u bytes\n",
		               (unsigned)m_mqtt.getBufferSize());
	}

	PropLog::event("[node] %s up; devices under \"%s\", node under \"%s\"\n", m_name,
	               m_base.empty() ? "<root>" : m_base.c_str(), m_nodeBase.c_str());
	PropLog::event("[node] press any key for detail, escape for quiet\n");
}

bool PropNode::tryConnect() {
	std::string statusTopic = nodeTopic("status");
	std::string clientId = std::string("prop-") + m_name;

	PropLog::event("[node] connecting to %s:%u ... ", m_host, m_port);
	bool ok = m_mqtt.connect(clientId.c_str(), m_user, m_password, statusTopic.c_str(),
	                         /*willQos*/ 1, /*willRetain*/ true, "{\"online\":false}",
	                         /*cleanSession*/ true);
	if (!ok) {
		PropLog::event("failed (state %d)\n", m_mqtt.state());
		return false;
	}
	// Nagle has to be disabled on a live socket, so this happens after connect
	// rather than at setup. Small MQTT writes held back waiting for an ACK
	// stall the exchange both ways: the broker ends up batching its sends to
	// us too, which turns a steady 30fps animation into a few clumps a second.
	m_link->setNoDelay(true);

	PropLog::event("connected\n");
	return true;
}

void PropNode::onConnected() {
	std::string statusTopic = nodeTopic("status");
	m_mqtt.publish(statusTopic.c_str(), "{\"online\":true}", true);
	publishInfo();

	for (auto &entry : m_handlers) {
		m_mqtt.subscribe(entry.first.c_str(), m_subscribeQos);
	}

	// Retained state for every device, so a subscriber that connects later --
	// or a restarted backend -- immediately knows the whole prop's state
	// without a round trip. This replaces polling entirely.
	for (auto *device : m_devices) {
		device->publishState();
	}
}

void PropNode::publishInfo() {
	PropWriter w(m_out, m_capacity, nullptr);
	w.set("name", m_name);
	w.set("build", m_build);
	w.set("link", m_link ? m_link->name() : "none");
	if (m_link) {
		w.set("ip", m_link->ip().toString().c_str());
	}
	w.set("capacity", (uint32_t)m_capacity);
	size_t len = w.finish();
	if (len) {
		std::string topic = nodeTopic("info");
		m_mqtt.publish(topic.c_str(), (const uint8_t *)m_out, len, true);
	}
}

void PropNode::startOta() {
	ArduinoOTA.setHostname(m_name);
	if (m_otaPassword) {
		ArduinoOTA.setPassword(m_otaPassword);
	}
	ArduinoOTA.onStart([this]() { onOtaStart(); });
	ArduinoOTA.onEnd([]() { PropLog::event("\n[ota] complete, rebooting\n"); });
	ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
		static int lastPercent = -1;
		int percent = total ? (int)((done * 100ULL) / total) : 0;
		if (percent != lastPercent && percent % 10 == 0) {
			lastPercent = percent;
			PropLog::event("[ota] %d%%\n", percent);
		}
	});
	ArduinoOTA.onError([](ota_error_t error) { PropLog::event("[ota] error %u\n", error); });
	ArduinoOTA.begin();
	m_otaStarted = true;
	PropLog::event("[node] OTA ready, advertised as %s.local\n", m_name);
}

void PropNode::onOtaStart() {
	PropLog::event("[ota] update starting\n");
	// Say why we are going away before we go away. The LWT would fire anyway,
	// but it cannot distinguish a deliberate update from a crash or a pulled
	// cable, and that distinction is the whole value of a status topic.
	if (m_mqtt.connected()) {
		std::string statusTopic = nodeTopic("status");
		m_mqtt.publish(statusTopic.c_str(), "{\"online\":false,\"reason\":\"update\"}", true);
		m_mqtt.disconnect();
	}
	m_wasConnected = false;
}

void PropNode::loop() {
	if (!m_begun) {
		return;
	}

	m_loops++;
	PropLog::poll();
	reportStatus();

	// Inputs for the devices that are about to run.
	for (auto &hook : m_loopStart) {
		hook();
	}

	if (m_link) {
		networkLoop();
	}

	// Devices run whether or not the broker is reachable: debouncing and
	// hysteresis stay accurate across an outage, so the state published on
	// reconnect is current rather than stale.
	for (auto *device : m_devices) {
		device->loop();
	}

	// Outputs that several devices contributed to, pushed before the next
	// pass spends any time fetching inputs.
	for (auto &hook : m_loopEnd) {
		hook();
	}
}

void PropNode::reportStatus() {
	// The "is what I expect even happening" line: how fast the loop is turning,
	// how much traffic is moving each way, and whether the broker is there.
	if (!PropLog::verbose()) {
		m_lastStatusMs = millis();
		m_loops = 0;
		m_lastStatusReceived = m_received;
		m_lastStatusPublished = m_published;
		return;
	}
	uint32_t now = millis();
	uint32_t elapsed = now - m_lastStatusMs;
	if ((int32_t)(now - m_lastStatusMs) < 1000) {
		return;
	}
	m_lastStatusMs = now;
	PropLog::detail("\n[node] %lu loops/s  in %lu/s  out %lu/s  %s  dropped %lu\n",
	                (unsigned long)(m_loops * 1000UL / elapsed),
	                (unsigned long)((m_received - m_lastStatusReceived) * 1000UL / elapsed),
	                (unsigned long)((m_published - m_lastStatusPublished) * 1000UL / elapsed),
	                m_mqtt.connected() ? "connected" : "offline",
	                (unsigned long)PropLog::dropped());
	m_loops = 0;
	m_lastStatusReceived = m_received;
	m_lastStatusPublished = m_published;
}

void PropNode::networkLoop() {
	// OTA needs an IP, so it cannot start in begin(). Starting it here also
	// means it recovers if the link comes up late.
	if (m_otaEnabled && !m_otaStarted && m_link->isConnected()) {
		startOta();
	}
	if (m_otaStarted) {
		// Once an update is underway this blocks until it finishes or fails,
		// so nothing below runs during a flash. That is what we want.
		ArduinoOTA.handle();
	}

	if (m_link->isConnected()) {
		if (!m_mqtt.connected()) {
			if (m_wasConnected) {
				PropLog::event("[node] broker connection lost\n");
				m_wasConnected = false;
			}
			// Gated so a down broker does not mean a connect attempt every
			// pass. The gate is rollover-proof, so a prop that sits connected
			// for months still reconnects correctly if the broker blips.
			if (m_reconnect.ready()) {
				if (tryConnect()) {
					m_backoffMs = ReconnectMinMs;
					m_wasConnected = true;
					onConnected();
				} else {
					m_reconnect.start(m_backoffMs);
					m_backoffMs = min(m_backoffMs * 2, ReconnectMaxMs);
				}
			}
		} else {
			// PubSubClient handles at most one inbound packet per loop() call.
			// Called once per pass, that meters a burst out one message per
			// iteration -- so an animation publishing several topics per frame
			// arrives in dribs, and whatever the strip happens to be showing
			// when it refreshes is a sample of a backlog rather than the
			// current frame. Sixteen fade steps become four.
			//
			// Draining instead. The extra calls cost a connected() and an
			// available() check each when there is nothing waiting.
			for (uint8_t packet = 0; packet < MaxInboundPerPass; packet++) {
				if (!m_mqtt.loop()) {
					break;
				}
			}
		}
	}
}

void PropNode::mqttTrampoline(char *topic, uint8_t *payload, unsigned int length) {
	if (s_instance) {
		s_instance->onMessage(topic, payload, length);
	}
}

void PropNode::onMessage(const char *topic, const uint8_t *payload, unsigned int length) {
	auto it = m_handlers.find(topic);
	if (it == m_handlers.end()) {
		PropLog::event("[node] message on unhandled topic %s\n", topic);
		return;
	}

	DeserializationError err = deserializePayload(*m_in, payload, length);
	if (err) {
		PropLog::event("[node] %s: bad payload (%s)\n", topic, err.c_str());
		return;
	}
	if (!m_in->is<JsonObject>()) {
		// Every payload is an object, in both directions. A bare scalar cannot
		// grow a field later without breaking every subscriber.
		PropLog::event("[node] %s: payload is not an object\n", topic);
		return;
	}

	m_received++;
	PropLog::mark('.');
	PropReader reader(m_in->as<JsonVariantConst>(), it->second.rename);
	it->second.handler(reader);
	m_in->clear();
}

PropWriter PropNode::beginPublish(PropDevice &device, const char *subtopic) {
	(void)subtopic;
	return PropWriter(m_out, m_capacity, &device.rename());
}

void PropNode::endPublish(PropWriter &writer, PropDevice &device, const char *subtopic,
                          bool retained) {
	size_t len = writer.finish();
	std::string topic = topicFor(device, subtopic);
	if (!len) {
		// Overflow or unbalanced nesting. Loud, and nothing goes on the wire --
		// a truncated payload would fail to parse at every subscriber.
		PropLog::event("[node] %s: payload did not fit in %u bytes, dropped\n", topic.c_str(),
		               (unsigned)m_capacity);
		return;
	}

	// Logged whether or not there is a broker, so a prop can be brought up and
	// tested on serial alone before the network exists. The '-' marks a
	// message that had nowhere to go.
	m_published++;
	PropLog::event("%s %s %s\n", m_mqtt.connected() ? "[pub]" : "[pub-]", topic.c_str(), m_out);

	if (!m_mqtt.connected()) {
		return;
	}
	if (!m_mqtt.publish(topic.c_str(), (const uint8_t *)m_out, len, retained)) {
		PropLog::event("[node] %s: publish failed\n", topic.c_str());
	}
}
