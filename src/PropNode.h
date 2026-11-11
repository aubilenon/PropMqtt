#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Cooldown.h"
#include "PropDevice.h"
#include "PropLink.h"
#include "PropReader.h"
#include "PropWriter.h"

/**
 * One node per board. Owns the link, the MQTT connection, the device list, and
 * the shared serialize/parse buffers.
 *
 * Topic layout, for a node named "parlor" with default base "props/parlor":
 *
 *      props/parlor/status        retained, {"online":true}; LWT sets false
 *      props/parlor/info          retained, node identity and IP
 *      props/parlor/<device>      retained, device state
 *      props/parlor/<device>/<cmd>  commands
 *
 * Buffers are allocated once at begin() and shared by every device -- devices
 * serialize one at a time inside loop(), so there is nothing to contend over.
 * Inbound and outbound are separate because an inbound handler very commonly
 * publishes in response, and sharing one buffer would let that clobber the
 * message still being read.
 */
class PropNode {
public:
	typedef std::function<void(PropReader &)> Handler;
	typedef std::function<void()> Hook;

private:
	static PropNode *s_instance;
	static void mqttTrampoline(char *topic, uint8_t *payload, unsigned int length);

	const char *m_name;
	const char *m_build;
	std::string m_base;      // device topics; empty by default
	std::string m_nodeBase;  // status, info, node-level commands

	PropLink *m_link;
	PubSubClient m_mqtt;
	const char *m_host;
	uint16_t m_port;
	const char *m_user;
	const char *m_password;

	// A handler plus the rename table of the device that registered it, so
	// inbound field names are translated the same way outbound ones are.
	struct HandlerEntry {
		Handler handler;
		const PropRename *rename;
	};

	std::vector<PropDevice *> m_devices;
	std::map<std::string, HandlerEntry> m_handlers;
	std::vector<Hook> m_loopStart;
	std::vector<Hook> m_loopEnd;

	size_t m_capacity;
	char *m_out;
	JsonDocument *m_in;

	Cooldown m_reconnect;
	uint32_t m_backoffMs;
	bool m_wasConnected;
	bool m_begun;

	uint32_t m_received;

	uint8_t m_subscribeQos;
	uint16_t m_keepaliveMs;
	uint32_t m_keepaliveSeq;
	Cooldown m_keepaliveGate;

	bool m_otaEnabled;
	bool m_otaStarted;
	const char *m_otaPassword;

	std::string topicFor(const PropDevice &device, const char *subtopic) const;
	/** base + leaf, e.g. "status" or "info". */
	std::string nodeTopic(const char *leaf) const;
	void networkLoop();
	void sendKeepalive();
	void onMessage(const char *topic, const uint8_t *payload, unsigned int length);
	bool tryConnect();
	void onConnected();
	void publishInfo();
	void startOta();
	void onOtaStart();

public:
	/** `name` identifies this board on the broker and in its client id. */
	explicit PropNode(const char *name);

	// --- Configuration. All of this must happen before begin(). ---
	void setLink(PropLink &link) { m_link = &link; }
	void setBroker(const char *host, uint16_t port = 1883);
	void setCredentials(const char *user, const char *password);
	/**
	 * Prefix for *device* topics -- the things game logic talks to. Empty by
	 * default, so devices sit at the root: "rope-1", "seg1", "seg1/set".
	 * Talking to a button or an LED shouldn't require knowing which board it
	 * happens to be wired to.
	 */
	void setBaseTopic(const char *base);

	/**
	 * Prefix for *node* topics -- status, info, and node-level commands.
	 * Defaults to the node name, so board-level things stay distinct between
	 * boards even when their devices share a flat namespace:
	 *
	 *     Esp32-Wall/status     Esp32-Wall/info
	 */
	void setNodeBaseTopic(const char *base);
	/**
	 * Size of the shared payload buffers, allocated once at begin().
	 *
	 * Sized for the largest *inbound* message, which is usually the binding
	 * constraint -- a multi-layer animation patch dwarfs anything a sensor
	 * publishes. The MQTT client's own buffer must hold topic + payload +
	 * header, and is set to match.
	 */
	void setPayloadCapacity(size_t bytes) { m_capacity = bytes; }
	/** Reported in the info topic. Handy for telling two deployments apart. */
	void setBuild(const char *build) { m_build = build; }

	/**
	 * Over-the-air updates, on by default.
	 *
	 * OTA starts once the link has an IP, and advertises over mDNS under the
	 * node name -- so you can flash by name rather than hunting for the IP of
	 * one prop among a roomful:
	 *
	 *      arduino-cli upload -b esp32:esp32:esp32-poe -p parlor.local .
	 *
	 * Requires a two-app-partition scheme, which is the default on esp32.
	 */
	/**
	 * Publish a tiny message to <nodeBase>/tick this often, to keep inbound
	 * traffic flowing. 0 disables it.
	 *
	 * This exists for a measured problem, not a theoretical one. A board that
	 * sends nothing receives high-rate inbound streams in clumps: messages sat
	 * at the broker and arrived 3-8 at a time, 200-250ms apart, turning a
	 * 30fps animation into four visible steps. Outbound traffic from the board
	 * -- any outbound traffic -- makes the stall disappear entirely.
	 *
	 * QoS 1 is not a substitute. PUBACKs only happen once a message has
	 * arrived, so the first of each burst still waits.
	 *
	 * Only worth enabling on props that *receive* at a high rate; one that
	 * takes an occasional command will never notice the latency. Match the
	 * interval to the inbound rate -- 33ms for a 30fps stream.
	 */
	/**
	 * QoS to subscribe at. Defaults to 1, which is not about reliability.
	 *
	 * QoS is negotiated per hop, so a subscription at 0 means the board sends
	 * nothing back no matter what QoS the publisher used. At 1 it replies with
	 * a PUBACK per message, and that outbound segment carries the TCP ACK the
	 * broker is waiting on -- which is what stops Nagle on the broker's socket
	 * from deadlocking against lwip's 250ms delayed-ACK timer and delivering a
	 * 30fps stream in clumps.
	 *
	 * Set to 0 only if duplicate deliveries would be harmful and the board
	 * receives nothing at a high rate.
	 */
	void setSubscribeQos(uint8_t qos) { m_subscribeQos = qos; }

	void setLinkKeepalive(uint16_t intervalMs) { m_keepaliveMs = intervalMs; }

	void setOtaEnabled(bool enabled) { m_otaEnabled = enabled; }
	void setOtaPassword(const char *password) { m_otaPassword = password; }

	void add(PropDevice &device);

	/**
	 * Work to do once per pass, outside any one device.
	 *
	 * Order within a pass is: start hooks, network, devices, end hooks. So a
	 * start hook is the place to fetch inputs for the devices about to run --
	 * reading a whole MCP23017 bank once rather than a transaction per pin --
	 * and an end hook is the place to push outputs that several devices
	 * contributed to, such as a single FastLED.show() for a strip carved into
	 * segments.
	 *
	 * The split matters even though the two ends of a loop are microseconds
	 * apart: it puts the output push before the next pass's input fetch, so a
	 * value written this pass is on the wire before anything spends time
	 * reading for the next one.
	 *
	 * Hooks run whether or not the network is up.
	 */
	void onLoopStart(Hook hook) { m_loopStart.push_back(hook); }
	void onLoopEnd(Hook hook) { m_loopEnd.push_back(hook); }

	void begin();
	void loop();

	bool connected() { return m_mqtt.connected(); }
	/** Inbound messages dispatched to a handler since boot. */
	uint32_t receivedCount() const { return m_received; }
	const char *name() const { return m_name; }
	const std::string &baseTopic() const { return m_base; }
	PropLink *link() { return m_link; }

	/**
	 * Register a command handler on an absolute topic. Devices normally use
	 * subscribeCommand() instead.
	 */
	void on(const std::string &topic, Handler handler, const PropRename *rename = nullptr);

	/** Register a handler for <base>/<device>/<command>. */
	void subscribeCommand(PropDevice &device, const char *command, Handler handler);

	// --- Used by PropDevice; not usually called directly. ---
	PropWriter beginPublish(PropDevice &device, const char *subtopic);
	void endPublish(PropWriter &writer, PropDevice &device, const char *subtopic, bool retained);
};
