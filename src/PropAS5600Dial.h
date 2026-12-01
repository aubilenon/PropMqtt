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
 *   settle      After motion stops, publish the resting angle, ignoring the
 *               deadband. Without this the broker's idea of the dial can sit
 *               permanently up to one deadband off: you stop just inside the
 *               threshold and the error never gets corrected. For a dial
 *               puzzle the resting value is the one that matters.
 *   noise       How much a reading can wander while the dial is physically
 *               still. Readings within this of the tracked angle are not
 *               motion, and a settled angle within this of the last published
 *               value is not worth republishing.
 *
 * That last one earns its keep: an AS5600 at rest wanders a couple of LSB
 * (~0.09 degrees each), more with a distant magnet. Set the noise floor below
 * that and the jitter reads as motion, which arms the settle timer, which
 * publishes the same angle over and over.
 *
 * Publishes {"angle":123.4,"raw_value":1404,"raw_range":4096,"magnet":"ok"}
 * retained.
 *
 * `raw_value` is the same position as `angle`, as an integer out of
 * `raw_range` -- so raw_value / raw_range * 360 == angle. It is the AS5600's
 * native 12-bit reading *after* the zero-point calibration has been applied,
 * so raw_value 0 is wherever the dial was last zeroed. Consumers that would
 * rather work in integers than floats can ignore `angle` entirely.
 *
 * Zeroing works like taring a scale: point the dial at its zero mark and
 * publish {} to <path>/zero. The new zero point is saved to NVS (the
 * esp32 Preferences store) under the device path, so it survives reboots and
 * OTA updates, and two copies of a prop can run the same binary. Don't publish
 * the command retained -- the broker would replay it on every reconnect and
 * re-zero wherever the dial happens to sit.
 */
class PropAS5600Dial : public PropDevice {
	AS5600 &m_encoder;
	float m_zeroAt;
	float m_deadband;
	uint16_t m_minIntervalMs;
	uint16_t m_settleMs;
	float m_noise;

	bool m_reversed;
	float m_angle;      // tracked angle, updated only on real motion
	uint16_t m_raw;     // the reading m_angle was derived from
	float m_published;  // last value sent
	bool m_moving;
	bool m_hasPublished;
	Cooldown m_rateGate;
	OneShot m_settle;
	Cooldown m_healthGate;
	const char *m_magnet;
	const char *m_magnetPending;

	void publishAngle();
	void refreshHealth();
	/** Make the dial's current physical position read as zero, and save it. */
	void zeroHere();
	/** Decode a STATUS register byte into one of the magnet labels. */
	static const char *magnetLabel(uint8_t status);

public:
	/**
	 * `zeroAtDegrees` is the *uncalibrated reading you want to call zero*. It
	 * is only a fallback: a zero point saved by the zero command takes
	 * precedence, so normally leave this at 0 and zero each prop over MQTT.
	 * Applied in software by the AS5600 library, so there is no OTP burn and
	 * no risk of a permanent mistake.
	 *
	 * `path` doubles as the NVS key, which is limited to 15 characters.
	 */
	PropAS5600Dial(const char *path, AS5600 &encoder, float zeroAtDegrees = 0.0f,
	               float deadbandDegrees = 1.5f, uint16_t minIntervalMs = 50,
	               uint16_t settleMs = 150, float noiseDegrees = 0.45f);

	/** Call Wire.begin() in the sketch first; this sets up the encoder. */
	virtual void begin();
	virtual void loop();
	virtual void writeState(PropWriter &writer);
	virtual void subscribe();

	/** Reverse the direction the dial counts in. Call before begin(). */
	void setReversed(bool reversed) { m_reversed = reversed; }

	float angle() const { return m_angle; }
};
