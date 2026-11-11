#pragma once
#include <Arduino.h>
#include <WiFi.h>
#if !defined(PROPMQTT_NO_ETHERNET)
#include <ETH.h>
#endif

/**
 * The network link, below MQTT.
 *
 * Deliberately separate from the MQTT layer: the link answers "do I have an IP
 * address", the node answers "am I talking to a broker". Conflating them makes
 * a dropped broker look like a dropped cable.
 */
class PropLink {
public:
	virtual void begin() = 0;
	virtual bool isConnected() = 0;
	virtual IPAddress ip() = 0;
	/** The TCP client the MQTT layer should use. */
	virtual Client &client() = 0;
	/**
	 * Turn Nagle off (or on) for the live socket. Must be called while
	 * connected -- it is a socket option, so there is nothing to set before
	 * the socket exists.
	 */
	virtual void setNoDelay(bool enabled) = 0;
	virtual const char *name() const = 0;
	virtual ~PropLink() {}
};

#if !defined(PROPMQTT_NO_ETHERNET)
/**
 * Ethernet, including PoE boards such as the Olimex ESP32-POE, where the board
 * variant supplies the PHY configuration and a bare ETH.begin() is correct.
 */
class EthLink : public PropLink {
	static bool s_up;
	static void onEvent(arduino_event_id_t event);
	WiFiClient m_client;
	bool m_staticIp;
	IPAddress m_ip, m_gateway, m_subnet, m_dns;

public:
	EthLink();
	void configureStaticIp(IPAddress ip, IPAddress gateway, IPAddress subnet,
	                       IPAddress dns = IPAddress(0, 0, 0, 0));
	virtual void begin();
	virtual bool isConnected();
	virtual IPAddress ip();
	virtual Client &client() { return m_client; }
	virtual void setNoDelay(bool enabled) { m_client.setNoDelay(enabled); }
	virtual const char *name() const { return "ethernet"; }
};
#endif

class WiFiLink : public PropLink {
	const char *m_ssid;
	const char *m_password;
	WiFiClient m_client;

public:
	WiFiLink(const char *ssid, const char *password);
	virtual void begin();
	virtual bool isConnected();
	virtual IPAddress ip();
	virtual Client &client() { return m_client; }
	virtual void setNoDelay(bool enabled) { m_client.setNoDelay(enabled); }
	virtual const char *name() const { return "wifi"; }
};
