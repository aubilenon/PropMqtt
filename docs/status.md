# Where things stand — 2026-11-10

A snapshot for picking the work back up, not documentation. The README is the
reference for how the library works and why; this file is the bit that goes
stale.

## Context

PropMqtt was started 2026-11-05 for a gig — the "2026 GDM" job. Two purposes at
once:

1. **A deliverable.** Firmware and hardware only; the client runs a Unity
   program that talks MQTT. Development runs about a month; **the actual show
   is a single day**, so durability budgets are short — wear, drift and
   long-run stability mostly don't apply.
2. **A design exploration** for a possible transport rework of libTrivium
   (`~/code/trivium/software/lib/libTrivium`), which currently speaks OSC. Jesse
   finds OSC esoteric and expects MQTT to be a better basis if libTrivium is
   ever open-sourced. He still wants OSC for his own rooms — Max/MSP is the
   backend there.

## What exists and works on hardware

Two boards, both Olimex ESP32-POE on Ethernet, broker is mosquitto on the Mac
at `192.168.123.4`. Sketches live **outside this repo** at
`~/code/Handstand/2026GDM/`:

- **`Esp32-Console/`** — AS5600 dial (a 24-hour clock face with one hand) on
  I2C, and a 3-way selector on GPIO 39/36/35. Verified working with the client.
  Topics `clock` and `selector`. Field names renamed per-instance via
  `rename()`; the consumer wants integer `position`/`steps` rather than an
  angle, which `raw_value`/`raw_range` provide.
- **`Esp32-Wall/`** — three rope-pull buttons on GPIO 39/36/35 and 12 WS2812B
  LEDs on **GPIO 33** split into three segments of four. Topics `rope-1..3`
  (field renamed to `pulled`) and `seg1..3`.
- **`tests/`** — `lightshow.py` drives the wall's segments at 30fps over MQTT
  (weather / spectrum / wind, rope presses change modes) and `sniff.py` reports
  inter-arrival timing for a topic. Both use `tests/.venv`.

Animation is driven entirely by repeated MQTT publishes. No firmware change is
needed to change an effect — that is deliberate and should stay true.

## Things that cost real time, so don't rediscover them

**Inbound stalls if the board never transmits.** Mosquitto leaves Nagle on
(`set_tcp_nodelay` defaults to false) and lwip delays ACKs up to 250ms, so they
deadlock: a 30fps stream arrived as clumps of 3–8 messages 250ms apart and a
half-second crossfade showed three or four steps. Fixed by subscribing at
**QoS 1** so the board PUBACKs each message and the TCP ACK rides along.
`setSubscribeQos(0)` opts out and reintroduces the stall.

The debugging detour on this was long. What finally worked was bisecting by
*direction* — have the board publish at 30Hz and time it from the Mac — not
more theorising. Note also that a sniffer running on the broker's own host
cannot reproduce the problem, because loopback never deadlocks; that invalid
control sent the investigation sideways for a while.

**Fades need perceptual mixing.** WS2812 PWM is linear, eyes aren't.
`lightshow.py` interpolates in perceptual space (gamma 2.2) and encodes back to
PWM; a linear mix had a 9.4× spread in perceptual step size versus 1.6× now.

**`setOffset()` on the AS5600 adds to the reading**, so `PropAS5600Dial` negates
`zeroAtDegrees` internally — the parameter means "the reading you want to call
zero". The constructor value is now only a fallback: the dial is zeroed by
publishing `{}` to `<path>/zero`, which saves to NVS.

## Open items

- `PropLedRefresh::instance().setInterval(15)` in the wall sketch was chosen to
  dodge a beat frequency against the 33ms stream. Worth checking whether the
  30ms default is now indistinguishable.
- Jesse has "other ideas for a robust serial debugging interface" beyond
  `PropLog`'s any-key/escape toggle. Taking MQTT commands from serial was
  mentioned as a maybe-later.
- Start-of-loop hooks exist (`PropNode::onLoopStart`) specifically so MCP23017
  bank prefetch can land there — read a whole bank once instead of a
  transaction per pin. Deliberately not built yet; he wants a good test setup
  before trusting the results.
- `AnalogPin` was ported from libTrivium and then removed, because arduino-cli
  compiles every `.cpp` in `src/` regardless of includes, making MCP3008 a hard
  build dependency for nothing. Re-add alongside the first device that needs it.
  The real fix is splitting into one library per device family, the way Adafruit
  does with `Adafruit_BusIO` — his idea, explicitly deferred.
- Flash is at 88% of one app partition. `min_spiffs` buys ~600KB if it tightens.
- The clock faceplate has engraving errors (numerals 21–23 missing a leading X,
  and a duplicate VII). Known; his to fix.

## Working style notes

Measure before proposing fixes — several theories here were plausible and
wrong, and he has strong hands-on instincts about LED animation that were right
when my analysis wasn't. He pushes back on unasked-for complexity and on
frontloading work; prototypes in people's hands beat polish. Commit messages
are a single line, no body, **no Claude attribution trailers**.
