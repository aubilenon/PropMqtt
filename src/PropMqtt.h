#pragma once

/**
 * PropMqtt -- MQTT interface for escape room prop hardware.
 *
 * Include this one header to get everything.
 *
 * The design principle is the same one libTrivium is built on: hide the
 * hardware fussiness so that broker traffic reflects meaningful changes in
 * game state rather than electrical noise. Debouncing, hysteresis, settle
 * detection and rate limiting all happen here, not in whatever is subscribing.
 *
 * Shape of a sketch:
 *
 *      #include <PropMqtt.h>
 *
 *      EthLink link;
 *      PropNode node("parlor");
 *      AS5600 encoder;
 *
 *      PropDigitalInput doorSwitch("door", 4);
 *      PropAS5600Dial   dial("dial", encoder, 37.5);
 *
 *      void setup() {
 *          Serial.begin(115200);
 *          Wire.begin();
 *          node.setLink(link);
 *          node.setBroker("192.168.1.10");
 *          node.add(doorSwitch);
 *          node.add(dial);
 *          node.begin();
 *      }
 *
 *      void loop() { node.loop(); }
 */

#include "Cooldown.h"
#include "IOPin.h"
#include "PropAS5600Dial.h"
#include "PropDevice.h"
#include "PropDigitalInput.h"
#include "PropInputMode.h"
#include "PropLedRefresh.h"
#include "PropLedSegment.h"
#include "PropLink.h"
#include "PropLog.h"
#include "PropNWaySwitch.h"
#include "PropNode.h"
#include "PropReader.h"
#include "PropRename.h"
#include "PropWriter.h"
