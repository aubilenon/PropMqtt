#include "PropAS5600Dial.h"

// Readings closer together than this count as "not moving" for settle
// detection. Roughly one AS5600 LSB (360/4096 = 0.088 degrees).
static const float MotionEpsilon = 0.15f;
static const uint32_t HealthIntervalMs = 2000;

/** a - b, wrapped into (-180, 180], so crossing zero is a small delta. */
static float angleDelta(float a, float b) {
	return fmodf(a - b + 540.0f, 360.0f) - 180.0f;
}

PropAS5600Dial::PropAS5600Dial(const char *path, AS5600 &encoder, float offsetDegrees,
                               float deadbandDegrees, uint16_t minIntervalMs,
                               uint16_t settleMs)
	: PropDevice(path),
	  m_encoder(encoder),
	  m_offsetDegrees(offsetDegrees),
	  m_deadband(deadbandDegrees),
	  m_minIntervalMs(minIntervalMs),
	  m_settleMs(settleMs),
	  m_reversed(false),
	  m_angle(0.0f),
	  m_published(0.0f),
	  m_moving(false),
	  m_magnet("unknown") {}

void PropAS5600Dial::begin() {
	m_encoder.begin();
	m_encoder.setDirection(m_reversed ? AS5600_COUNTERCLOCK_WISE : AS5600_CLOCK_WISE);
	if (m_offsetDegrees != 0.0f) {
		m_encoder.setOffset(m_offsetDegrees);
	}

	m_rateGate.begin();
	m_healthGate.begin();
	refreshHealth();

	m_angle = m_encoder.readAngle() * AS5600_RAW_TO_DEGREES;
	m_published = m_angle;
	Serial.printf("[%s] dial at %.1f degrees, magnet %s\n", path(), m_angle, m_magnet);
}

void PropAS5600Dial::refreshHealth() {
	if (!m_encoder.detectMagnet()) {
		m_magnet = "absent";
	} else if (m_encoder.magnetTooWeak()) {
		m_magnet = "weak";
	} else {
		m_magnet = "ok";
	}
}

void PropAS5600Dial::loop() {
	// Unconditional so the gates' anchors stay fresh regardless of activity.
	bool rateReady = m_rateGate.ready();
	bool settled = m_settle.fired();
	bool healthReady = m_healthGate.ready();

	if (healthReady) {
		const char *was = m_magnet;
		refreshHealth();
		m_healthGate.start(HealthIntervalMs);
		if (was != m_magnet) {
			Serial.printf("[%s] magnet %s -> %s\n", path(), was, m_magnet);
			publishAngle();
			return;
		}
	}

	float angle = m_encoder.readAngle() * AS5600_RAW_TO_DEGREES;

	// Any change at all re-arms the settle timer. This tracks motion, not
	// publish-worthiness, so it uses the raw reading rather than the deadband.
	if (fabsf(angleDelta(angle, m_angle)) > MotionEpsilon) {
		m_angle = angle;
		m_moving = true;
		m_settle.arm(m_settleMs);
	}

	// Motion has stopped: publish the resting value even if it is inside the
	// deadband, so the broker ends up with the true final position.
	if (settled && m_moving) {
		m_moving = false;
		publishAngle();
		return;
	}

	if (rateReady && fabsf(angleDelta(m_angle, m_published)) >= m_deadband) {
		publishAngle();
	}
}

void PropAS5600Dial::publishAngle() {
	m_published = m_angle;
	m_rateGate.start(m_minIntervalMs);
	publishState();
}

void PropAS5600Dial::writeState(PropWriter &writer) {
	writer.set("angle", m_angle, 2);
	writer.set("magnet", m_magnet);
}
