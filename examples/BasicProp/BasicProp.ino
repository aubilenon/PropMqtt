/**
 * A prop with one dial and two switches.
 *
 * Publishes, with the broker retaining each:
 *
 *      props/parlor/status   {"online":true}
 *      props/parlor/info     {"name":"parlor","ip":"192.168.1.42",...}
 *      props/parlor/dial     {"angle":123.45,"magnet":"ok"}
 *      props/parlor/door     {"state":1}
 *      props/parlor/drawer   {"position":1}
 *
 * Watch it all with:
 *
 *      mosquitto_sub -h 192.168.1.10 -v -t 'props/parlor/#'
 */

#include <PropMqtt.h>
#include <Wire.h>

// Ethernet, for PoE boards like the Olimex ESP32-POE.
// For a WiFi board: WiFiLink ethLink("ssid", "password");
EthLink ethLink;

PropNode node("parlor");

AS5600 encoder;

// Dial: 37.5 degree mounting offset, 1.5 degree deadband.
PropAS5600Dial dial("dial", encoder, 37.5);

// Switches wired between the pin and ground, so closed reads as 1.
PropDigitalInput doorSwitch("door", 4);
PropDigitalInput drawerSwitch("drawer", 5);

// A 4-position rotary selector: one pin per position, common to ground.
// Publishes {"position":0..3}. Must outlive the device -- hence file scope.
IOPin selectorPins[] = {13, 14, 15, 16};
PropNWaySwitch selector("selector", 4, selectorPins);

void setup() {
	Serial.begin(115200);
	delay(200);

	Wire.begin();

	node.setLink(ethLink);
	node.setBroker("192.168.1.10");
	node.setBuild(__DATE__ " " __TIME__);

	// This prop publishes nothing large. Raise it when the animation
	// subsystem lands, since inbound layer patches are what need the room.
	node.setPayloadCapacity(512);

	// Same hardware, different field name on the wire for this instance.
	drawerSwitch.rename("state", "position");

	node.add(dial);
	node.add(doorSwitch);
	node.add(drawerSwitch);
	node.add(selector);

	node.begin();
}

void loop() {
	node.loop();
}
