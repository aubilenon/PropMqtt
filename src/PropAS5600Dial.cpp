#include "PropAS5600Dial.h"

#include <Preferences.h>

#include "PropLog.h"
#include "PropNode.h"

// NVS namespace for saved zero points, keyed by device path. NVS limits both
// namespace and key to 15 characters.
static const char *ZeroNamespace = "as5600-zero";
static const size_t NvsKeyMax = 15;

static const uint32_t HealthIntervalMs = 2000;

// The AS5600 is a 12-bit absolute encoder, so a full turn is 4096 counts.
// Reported alongside the value so a consumer never has to hardcode it.
static const int32_t RawRange = 4096;

// AS5600 STATUS register bits.
static const uint8_t StatusMagnetHigh = 0x08;    // MH: magnet too strong (too close)
static const uint8_t StatusMagnetLow = 0x10;     // ML: magnet too weak (too far)
static const uint8_t StatusMagnetDetect = 0x20;  // MD

/** a - b, wrapped into (-180, 180], so crossing zero is a small delta. */
static float angleDelta(float a, float b) {
	return fmodf(a - b + 540.0f, 360.0f) - 180.0f;
}

PropAS5600Dial::PropAS5600Dial(const char *path, AS5600 &encoder, float zeroAtDegrees,
                               float deadbandDegrees, uint16_t minIntervalMs,
                               uint16_t settleMs, float noiseDegrees)
	: PropDevice(path),
	  m_encoder(encoder),
	  m_zeroAt(zeroAtDegrees),
	  m_deadband(deadbandDegrees),
	  m_minIntervalMs(minIntervalMs),
	  m_settleMs(settleMs),
	  m_noise(noiseDegrees),
	  m_reversed(false),
	  m_angle(0.0f),
	  m_raw(0),
	  m_published(0.0f),
	  m_moving(false),
	  m_hasPublished(false),
	  m_magnet("unknown"),
	  m_magnetPending("unknown") {}

void PropAS5600Dial::begin() {
	m_encoder.begin();
	m_encoder.setDirection(m_reversed ? AS5600_COUNTERCLOCK_WISE : AS5600_CLOCK_WISE);

	// A saved zero point beats the compiled-in one. Opened read-write even
	// though we only read: a read-only open of a namespace that has never been
	// written fails and logs an error on every first boot.
	const char *zeroSource = "default";
	if (strlen(path()) > NvsKeyMax) {
		PropLog::event("[%s] path longer than %u chars; zero point cannot be saved\n", path(),
		               (unsigned)NvsKeyMax);
	} else {
		Preferences prefs;
		if (prefs.begin(ZeroNamespace, false)) {
			if (prefs.isKey(path())) {
				m_zeroAt = prefs.getFloat(path(), m_zeroAt);
				zeroSource = "saved";
			}
			prefs.end();
		}
	}
	// setOffset() *adds* to the raw reading, so to make m_zeroAt report as zero
	// the hardware offset is its negation. The library normalizes negatives
	// into 0..4095 itself.
	m_encoder.setOffset(-m_zeroAt);

	m_rateGate.begin();
	m_healthGate.begin();
	refreshHealth();
	m_magnet = m_magnetPending;  // adopt the first reading without hysteresis

	m_raw = m_encoder.readAngle();
	m_angle = m_raw * AS5600_RAW_TO_DEGREES;
	m_published = m_angle;
	PropLog::event("[%s] dial at %.2f degrees (%u/%ld), magnet %s, zero %.2f (%s)\n", path(),
	               m_angle, m_raw, (long)RawRange, m_magnet, m_zeroAt, zeroSource);
}

void PropAS5600Dial::subscribe() {
	node()->subscribeCommand(*this, "zero", [this](PropReader &) { zeroHere(); });
}

void PropAS5600Dial::zeroHere() {
	// A fresh reading rather than m_raw: the tracked value can lag the real
	// position by up to the noise floor.
	uint16_t raw = m_encoder.readAngle();
	// The library applies the offset first and the direction flip after it, so
	// undo the flip to get back to offset-relative counts.
	if (m_reversed) {
		raw = (RawRange - raw) & (RawRange - 1);
	}
	// raw is (physical - zeroAt), so the physical reading here is their sum.
	m_zeroAt = fmodf(m_zeroAt + raw * AS5600_RAW_TO_DEGREES, 360.0f);
	m_encoder.setOffset(-m_zeroAt);

	bool saved = false;
	if (strlen(path()) <= NvsKeyMax) {
		Preferences prefs;
		if (prefs.begin(ZeroNamespace, false)) {
			saved = prefs.putFloat(path(), m_zeroAt) == sizeof(float);
			prefs.end();
		}
	}
	PropLog::event("[%s] zeroed at %.2f degrees%s\n", path(), m_zeroAt,
	               saved ? ", saved" : ", NOT SAVED (lost on reboot)");

	// Publish the new zero straight away rather than waiting for motion.
	m_raw = m_encoder.readAngle();
	m_angle = m_raw * AS5600_RAW_TO_DEGREES;
	m_moving = false;
	publishAngle();
}

const char *PropAS5600Dial::magnetLabel(uint8_t status) {
	// ML and MH are the actionable diagnoses, so they win over MD: a magnet
	// that is present but too far sets ML and clears MD, and reporting that as
	// "absent" sends you looking for a wiring fault instead of a spacer.
	if (status & StatusMagnetLow) {
		return "weak";
	}
	if (status & StatusMagnetHigh) {
		return "strong";
	}
	if (status & StatusMagnetDetect) {
		return "ok";
	}
	return "absent";
}

void PropAS5600Dial::refreshHealth() {
	// One I2C read. The library's magnetDetected()/magnetTooWeak()/
	// magnetTooStrong() each re-read STATUS, which would be three.
	m_magnetPending = magnetLabel(m_encoder.readStatus());
}

void PropAS5600Dial::loop() {
	// Called unconditionally so the gates' anchors stay fresh regardless of
	// whether anyone ever turns the dial.
	bool rateReady = m_rateGate.ready();
	bool settled = m_settle.fired();
	bool healthReady = m_healthGate.ready();

	if (healthReady) {
		const char *previous = m_magnetPending;
		refreshHealth();
		m_healthGate.start(HealthIntervalMs);
		// Two agreeing polls before believing a change, so a magnet sitting
		// right on the ML threshold does not oscillate the status -- and with
		// it the payload -- every two seconds.
		if (m_magnetPending == previous && m_magnetPending != m_magnet) {
			PropLog::event("[%s] magnet %s -> %s\n", path(), m_magnet, m_magnetPending);
			m_magnet = m_magnetPending;
			publishAngle();
			return;
		}
	}

	uint16_t raw = m_encoder.readAngle();
	float angle = raw * AS5600_RAW_TO_DEGREES;

	// Motion is measured against the tracked angle rather than the previous
	// reading, so a slow turn still accumulates past the noise floor instead
	// of being filtered out one small step at a time.
	if (fabsf(angleDelta(angle, m_angle)) > m_noise) {
		m_angle = angle;
		m_raw = raw;  // kept in step with m_angle, not re-read at publish time
		m_moving = true;
		m_settle.arm(m_settleMs);
	}

	// Motion has stopped: publish the resting value even if it is inside the
	// deadband -- but only if it actually differs from what was last sent.
	// Without that check, jitter that trips the motion threshold republishes
	// an identical angle on every settle.
	if (settled && m_moving) {
		m_moving = false;
		if (!m_hasPublished || fabsf(angleDelta(m_angle, m_published)) > m_noise) {
			publishAngle();
			return;
		}
	}

	if (rateReady && fabsf(angleDelta(m_angle, m_published)) >= m_deadband) {
		publishAngle();
	}
}

void PropAS5600Dial::publishAngle() {
	m_published = m_angle;
	m_hasPublished = true;
	m_rateGate.start(m_minIntervalMs);
	publishState();
}

void PropAS5600Dial::writeState(PropWriter &writer) {
	writer.set("angle", m_angle, 2);
	writer.set("raw_value", (int32_t)m_raw);
	writer.set("raw_range", RawRange);
	writer.set("magnet", m_magnet);
}
