#include "PropLink.h"

#if !defined(PROPMQTT_NO_ETHERNET)

bool EthLink::s_up = false;

EthLink::EthLink() : m_staticIp(false) {}

void EthLink::configureStaticIp(IPAddress ip, IPAddress gateway, IPAddress subnet,
                                IPAddress dns) {
	m_staticIp = true;
	m_ip = ip;
	m_gateway = gateway;
	m_subnet = subnet;
	m_dns = dns;
}

void EthLink::onEvent(arduino_event_id_t event) {
	switch (event) {
		case ARDUINO_EVENT_ETH_START:
			Serial.println("[link] ethernet started");
			break;
		case ARDUINO_EVENT_ETH_CONNECTED:
			Serial.println("[link] cable connected");
			break;
		case ARDUINO_EVENT_ETH_GOT_IP:
			Serial.print("[link] ip ");
			Serial.print(ETH.localIP());
			Serial.printf(" (%s, %d Mbps)\n", ETH.fullDuplex() ? "full duplex" : "half duplex",
			              ETH.linkSpeed());
			s_up = true;
			break;
		case ARDUINO_EVENT_ETH_LOST_IP:
		case ARDUINO_EVENT_ETH_DISCONNECTED:
			Serial.println("[link] ethernet down");
			s_up = false;
			break;
		case ARDUINO_EVENT_ETH_STOP:
			Serial.println("[link] ethernet stopped");
			s_up = false;
			break;
		default:
			break;
	}
}

void EthLink::begin() {
	Network.onEvent(onEvent);
	ETH.begin();
	if (m_staticIp) {
		ETH.config(m_ip, m_gateway, m_subnet, m_dns);
	}
}

bool EthLink::isConnected() { return s_up; }

IPAddress EthLink::ip() { return ETH.localIP(); }

#endif  // PROPMQTT_NO_ETHERNET

WiFiLink::WiFiLink(const char *ssid, const char *password)
	: m_ssid(ssid), m_password(password) {}

void WiFiLink::begin() {
	WiFi.mode(WIFI_STA);
	WiFi.setAutoReconnect(true);
	WiFi.begin(m_ssid, m_password);
}

bool WiFiLink::isConnected() { return WiFi.status() == WL_CONNECTED; }

IPAddress WiFiLink::ip() { return WiFi.localIP(); }
