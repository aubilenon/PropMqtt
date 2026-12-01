# PropMqtt

An MQTT interface for escape room prop hardware on ESP32.

The library's job is to hide hardware fussiness so that broker traffic reflects
**meaningful changes in game state** rather than electrical noise. Debouncing,
hysteresis, settle detection and rate limiting all happen on the prop, not in
whatever is subscribing.

Status: early, but running on real hardware. Four device types (digital input,
N-way switch, AS5600 dial, LED segment) plus the node, transport and logging.
Built as a focused deliverable and as a design exploration for a possible
transport rework of libTrivium.

**`docs/status.md` is the handoff note** — where things stand, what's wired up,
what's deliberately deferred, and the findings that cost a day to pin down.

## A sketch

```cpp
#include <PropMqtt.h>
#include <Wire.h>

EthLink ethLink;              // or WiFiLink ethLink("ssid", "password");
PropNode node("parlor");
AS5600 encoder;

PropAS5600Dial   dial("dial", encoder);
PropDigitalInput doorSwitch("door", 4);
PropDigitalInput drawerSwitch("drawer", 5);

void setup() {
    Serial.begin(115200);
    Wire.begin();

    node.setLink(ethLink);
    node.setBroker("192.168.1.10");
    node.setPayloadCapacity(512);

    drawerSwitch.rename("state", "position");   // this instance only

    node.add(dial);
    node.add(doorSwitch);
    node.add(drawerSwitch);
    node.begin();
}

void loop() { node.loop(); }
```

The sketch is pure wiring: which pin is which device, what it's called, and how
it's calibrated. No protocol code.

## Topics

Two prefixes, because they have different audiences. **Device** topics are what
game logic talks to, and sit at the root by default — addressing a button
shouldn't require knowing which board it's wired to. **Node** topics are for
talking to the board itself, and are namespaced by node name so two boards
never clobber each other's status or LWT.

For a node named `parlor`:

| Topic | Retained | Payload |
|---|---|---|
| `<device>` | yes | device state |
| `<device>/<command>` | — | commands the device accepts |
| `parlor/status` | yes | `{"online":true}` — broker sets `false` via LWT |
| `parlor/info` | yes | `{"name":"parlor","ip":"...","build":"..."}` |

Both are settable: `setBaseTopic("wall")` puts devices under `wall/`, and
`setNodeBaseTopic(...)` moves the board-level topics.

A device owns a topic *namespace*, not a single topic, so a device that accepts
several different commands needs no special casing.

Watch a whole prop with:

```
mosquitto_sub -h 192.168.1.10 -v -t '#'
```

## Conventions

**Every payload is a JSON object**, including single-field ones. `{"state":1}`
can grow a second field without breaking any subscriber; a bare `1` cannot.

**Inbound payloads may also be MessagePack maps.** The format is detected per
message from the first byte, so senders can mix formats and nothing needs
configuring; handlers can't tell the difference. MessagePack is worth it for
large, frequent messages such as animation frames, and it adds a binary type:
`getBinary()` hands a handler raw bytes (e.g. a strip's RGB values) with no
number parsing at all. Outbound payloads are always JSON, so `mosquitto_sub`
stays readable.

**State is retained.** A subscriber that connects late — or a backend that
restarts — immediately knows the prop's full state with no round trip. This
replaces polling entirely.

**Absent means unchanged.** Inbound messages are patches, not complete state.
A device merges what it receives and leaves the rest alone, so the sender never
has to know what it previously set.

**One topic per thing that has a state.** A bank of switches is several
devices, not one device publishing an array. That's the MQTT convention, it's
what Home Assistant discovery expects, and adding a switch doesn't change the
payload shape of the switches already there.

## Serial logging

Quiet by default — startup, sensor events, warnings, errors. That's what a prop
sitting in a room should produce: enough that plugging in a cable tells you
whether anything is happening, and no more.

**Press any key** for running commentary: a `.` per inbound message, and a
status line each second.

```
[node] 1987 loops/s  in 16/s  out 2/s  connected  dropped 0
```

**Escape** returns to quiet.

The two write paths differ on purpose. `PropLog::event()` always prints and
will block if it has to; it's for things that are rare and matter.
`PropLog::detail()` and `mark()` print only when verbose and are **dropped**
rather than allowed to block.

That second rule is load-bearing. `Serial.write` blocks once the TX buffer
fills, so chatty logging becomes loop latency — and the symptom shows up as
sluggish message handling, which sends you debugging the wrong subsystem
entirely. The `dropped` counter tells you when output is being discarded.

## Design notes

**Devices determine content; the library determines syntax.** A device
describes its state by field name and never writes a brace or a quote:

```cpp
void PropAS5600Dial::writeState(PropWriter &w) {
    w.set("angle", m_angle, 2);
    w.set("magnet", m_magnet);
}
```

`PropWriter` serializes incrementally into the node's shared buffer, so there's
no field-count limit and nothing is stored per message. Overflow is tracked and
a writer that overflowed refuses to finish — a truncated payload never reaches
the broker, because every subscriber would fail to parse it.

**Per-instance field names.** `rename()` translates on the way to and from the
wire. Two instances of the same hardware can publish different field names
without the device class knowing it happened, which means never forking a
device class to satisfy somebody's existing broker schema.

**Buffers are allocated once** at `begin()` and shared by all devices, which
serialize one at a time inside `loop()`. Inbound and outbound are separate,
because an inbound handler commonly publishes in response and sharing one
buffer would let that clobber the message still being read.

Size the capacity for the largest *inbound* message — a multi-layer animation
patch dwarfs anything a sensor publishes. The MQTT client's buffer holds topic
+ payload + header and is set to match.

**Timing is rollover-proof.** `Cooldown` re-anchors its deadline every time it
finds it has passed, so a gate that sits idle for months still works. The usual
store-a-deadline-and-only-update-it-on-an-event pattern latches shut after 24.85
days (2^31 ms) of inactivity and stays shut for another 24.85 days. See
`src/Cooldown.h`.

**Subscriptions are QoS 1, and not for reliability.** MQTT QoS is negotiated
per hop, so a QoS 0 subscription means the board sends nothing back regardless
of what the publisher used. Mosquitto leaves Nagle enabled on client sockets
(`set_tcp_nodelay` defaults to false), and lwip delays ACKs for up to 250ms —
so a board that never transmits deadlocks against its own delayed-ACK timer:
the broker holds each frame waiting for an ACK, the ACK waits for the timer,
and a 30fps stream arrives as clumps of 3–8 messages 250ms apart. Measured,
not theorised; it turned a half-second crossfade into four visible steps.

Subscribing at QoS 1 makes the board PUBACK every message, and that segment
carries the pending TCP ACK. `setSubscribeQos(0)` opts out, at the cost of
that stall on any high-rate inbound stream.

Worth also setting `set_tcp_nodelay true` in `mosquitto.conf` — that fixes the
root cause for every client. QoS 1 is what makes a board behave on a broker you
don't control.

**Devices run during an outage.** Debouncing and hysteresis stay accurate while
the broker is unreachable, so the state published on reconnect is current rather
than stale.

## Devices

### `PropDigitalInput`

A single debounced input. Publishes `{"state":0|1}`.

```cpp
PropDigitalInput sw("door", /*pin*/ 4,
                    PropPullUpInverted,  // closed-to-ground reads as 1
                    /*debounceMs*/ 25);
```

## Pins

`IOPin` is carried over from libTrivium, so a device can sit on a native pin or
on an MCP23017 expander without knowing which:

```cpp
Adafruit_MCP23017 mcp;      // mcp.begin(0) for address 0x20

PropDigitalInput door("door", 4);              // native GPIO
PropDigitalInput latch("latch", IOPin(mcp, 3)); // expander pin 3
```

The `IOPin(int)` constructor is deliberately implicit, so a bare pin number
works anywhere an `IOPin` is wanted.

`AnalogPin` (native ADC channels and the MCP3008) was ported and then removed
again, because arduino-cli compiles every `.cpp` in a library's `src/`
regardless of what the sketch includes — so an unused `AnalogPin.cpp` still made
the MCP3008 library a hard build dependency. Cheap to re-add alongside the first
device that needs it. The real fix, for an eventual open-source release, is
splitting into one library per device family so dependencies follow usage, the
way Adafruit does it with `Adafruit_BusIO`.

### `PropNWaySwitch`

A rotary selector, or anything where exactly one of N contacts is active.
Publishes `{"position":0..N-1}`.

```cpp
IOPin selectorPins[] = {13, 14, 15, 16};     // must outlive the device
PropNWaySwitch selector("selector", 4, selectorPins);
```

**Invalid readings are never published.** No contact closed, or more than one,
is a sampling artifact rather than game state — the pins are read sequentially
(more so on an I2C expander), so even a switch that physically changes contacts
cleanly will be observed mid-transition. The last valid position is held
through the whole rotation, so a subscriber never receives a value it has to
filter out.

The consequence is that until the first valid reading there is no position to
report, so the device publishes nothing rather than inventing a placeholder —
its retained topic simply doesn't exist yet. An invalid reading that persists
past a second is reported on serial, so an unwired switch is diagnosable
without putting noise on the broker.

### `PropAS5600Dial`

An AS5600 magnetic encoder as an absolute dial — the game cares where it points,
not how it got there. Publishes
`{"angle":123.45,"raw_value":1404,"raw_range":4096,"magnet":"ok"}`.

`raw_value` is the same position as `angle`, as an integer out of `raw_range`,
so `raw_value / raw_range * 360 == angle`. It's the AS5600's native 12-bit
count *after* zero-point calibration, so `raw_value` 0 is wherever the dial was
last zeroed. Consumers that would rather work in integers can ignore
`angle` entirely — and `rename()` can drop either name onto whatever the
subscriber already expects.

**Zeroing** works like taring a scale: point the dial at its zero mark and send

```
mosquitto_pub -h <broker> -t dial/zero -m '{}'
```

The zero point is saved to NVS (the esp32 `Preferences` store) keyed by the
device path, so it survives reboots and OTA, and two copies of a prop run the
same binary — zero each one once after assembly. Don't publish it with `-r`:
the broker would replay it on every reconnect and re-zero wherever the dial
sits. NVS keys are capped at 15 characters, so keep the path that short.
Saved values are wiped by `erase_flash` or "Erase All Flash" uploads, not by
ordinary uploads.

```cpp
PropAS5600Dial dial("dial", encoder,
                    /*zeroAtDegrees*/  0,      // fallback if never zeroed
                    /*deadbandDegrees*/ 1.5,
                    /*minIntervalMs*/   50,
                    /*settleMs*/        150);
dial.setReversed(true);   // if the magnet got glued on backwards
```

Three behaviors keep the broker quiet without losing accuracy:

- **deadband** — publish only when the angle moves this far from the last
  *published* value, so AS5600 LSB jitter doesn't generate traffic forever.
- **rate limit** — a floor on the interval between publishes, so spinning the
  dial fast doesn't flood the broker.
- **settle** — after motion stops, publish the resting angle unconditionally,
  ignoring the deadband. Without this the broker's idea of the dial can sit
  permanently up to one deadband off: you stop just inside the threshold and the
  error is never corrected. For a dial puzzle the resting value is the one that
  matters.

`magnet` reports `ok`, `weak`, or `absent`, polled every two seconds. A dial
whose magnet has drifted out of range is a real failure mode, and this turns a
baffling intermittent into something diagnosable.

A crank or detented selector wants different behavior — motion events rather
than absolute position — and belongs in a separate device class rather than a
mode flag on this one.

## OTA updates

On by default. OTA starts once the link has an IP and advertises itself over
mDNS under the node name, so you can flash by name instead of hunting for the
IP of one prop among a roomful:

```
arduino-cli upload -b esp32:esp32:esp32-poe -p parlor.local examples/BasicProp
```

```cpp
node.setOtaPassword("something");   // optional
node.setOtaEnabled(false);          // if you'd rather not
```

Before an update begins the node publishes `{"online":false,"reason":"update"}`
to its status topic and disconnects cleanly. The LWT would fire regardless, but
it can't distinguish a deliberate update from a crash or a pulled cable — and
that distinction is most of what a status topic is for.

Requires a two-app-partition scheme, which is the esp32 default. The example
currently uses 81% of one partition; if that gets tight later, `min_spiffs`
buys roughly 600KB more.

## Building

```
arduino-cli lib install PubSubClient
arduino-cli lib install ArduinoJson
arduino-cli lib install AS5600
arduino-cli compile -b esp32:esp32:esp32-poe examples/BasicProp
```

Symlink the repo into your sketchbook so arduino-cli finds it:

```
ln -s ~/code/PropMqtt ~/Documents/Arduino/libraries/PropMqtt
```

## Tests

`test/run.sh` compiles the pure-logic pieces for the host and runs them. It
exists because the rollover behavior is otherwise untestable in a human
timeframe — `test/Arduino.h` provides a fake, settable `millis()`, so the tests
walk 60 simulated days in about a millisecond.

```
test/run.sh
```

This is separate from the firmware build, which is plain arduino-cli. It also
catches portability bugs, since `int32_t` is `int` on the host and `long` on
Xtensa.

## Not done yet

- Animated LED subsystem (the reason inbound payloads need room).
- Home Assistant MQTT discovery.
- Detented/crank AS5600 device.
- Broker discovery by name. The core has `CONFIG_LWIP_DNS_SUPPORT_MDNS_QUERIES`
  enabled, so `setBroker("broker.local")` should resolve through the normal
  path and retry for free inside the existing backoff loop. Worth pairing with
  an NVS-cached IP fallback, since mDNS dies quietly on networks with
  aggressive multicast filtering and the symptom is indistinguishable from a
  dead broker. Deferred until the basics are proven on hardware.
- `PubSubClient`'s reconnect blocks on the TCP handshake. Invisible on a healthy
  LAN, but with a broker down it's a multi-second stall per retry, which will
  show as stutter once animations are running. `espMqttClient` is the likely
  replacement; the writer/reader split means that's a one-file change.
