/**
 * A strip split into three independently addressable segments.
 *
 *      mosquitto_pub -h <broker> -t props/leds/top/set -m '{"color":"#ff8000"}'
 *      mosquitto_pub -h <broker> -t props/leds/mid/set -m '{"r":0,"g":255,"b":0}'
 *
 * Each segment publishes its colour retained on props/leds/<segment>, so the
 * strip's state survives a backend restart.
 */

#include <FastLED.h>
#include <PropMqtt.h>

static const int LedPin = 14;
static const int NumLeds = 60;

CRGB leds[NumLeds];

EthLink ethLink;
PropNode node("leds");

PropLedSegment top("top", &leds[0], 20);
PropLedSegment middle("mid", &leds[20], 20);
PropLedSegment bottom("bot", &leds[40], 20);

void setup() {
	Serial.begin(115200);
	delay(200);

	FastLED.addLeds<WS2812B, LedPin, GRB>(leds, NumLeds);
	FastLED.setBrightness(64);

	node.setLink(ethLink);
	node.setBroker("192.168.123.4");
	node.setBuild(__DATE__ " " __TIME__);

	node.add(top);
	node.add(middle);
	node.add(bottom);

	node.begin();
}

void loop() {
	node.loop();
}
