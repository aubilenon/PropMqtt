#pragma once
#include <AS5600.h>
#include <Arduino.h>

#include "Cooldown.h"
#include "PropDevice.h"

/**
 * An AS5600 magnetic encoder used as an absolute dial: the game cares where it
 * is pointing, not how it got there.
 *
 * (A crank or detented selector wants different behaviour -- motion events
 * rather than absolute position -- and should be a separate device class
 * rather than a mode flag on this one.)
 *
 * Three things keep the broker quiet without losing accuracy:
 *
 *   deadband    Publish only when the angle has moved this far from the last
 *               *published* value. Stops AS5600 LSB jitter from generating
 *               traffic forever while the dial sits still.
 *   rate limit  A floor on the interval between publishes, so spinning the
 *               dial fast does not flood the broker.
 *   settle      After motion stops, publish the resting angle unconditionally,
 *               ignoring the deadband. Without this the broker's idea of the
 *               dial can sit permanently up to one deadband off: you stop just
 *               inside the threshold and the error never gets corrected. For a
 *               dial puzzle the resting value is the one that matters.
 *
 * Publishes {"angle":123.4,"magnet":"ok"} retained.
 */
class PropAS5600Dial : public PropDevice {
	AS5600 &m_encoder;
	float m_offsetDegrees;
	float m_deadband;
	uint16_t m_minIntervalMs;
	uint16_t m_settleMs;

	bool m_reversed;
	float m_angle;      // most recent reading
	float m_published;  // last value sent
	bool m_moving;
	Cooldown m_rateGate;
	OneShot m_settle;
	Cooldown m_healthGate;
	const char *m_magnet;

	void publishAngle();
	void refreshHealth();

public:
	/**
	 * `offsetDegrees` is applied in software by the AS5600 library (no OTP
	 * burn) and should be in the range 0..360.
	 */
	PropAS5600Dial(const char *path, AS5600 &encoder, float offsetDegrees = 0.0f,
	               float deadbandDegrees = 1.5f, uint16_t minIntervalMs = 50,
	               uint16_t settleMs = 150);

	/** Call Wire.begin() in the sketch first; this sets up the encoder. */
	virtual void begin();
	virtual void loop();
	virtual void writeState(PropWriter &writer);

	/** Reverse the direction the dial counts in. Call before begin(). */
	void setReversed(bool reversed) { m_reversed = reversed; }

	float angle() const { return m_angle; }
};
