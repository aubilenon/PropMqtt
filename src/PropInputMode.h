#pragma once

/**
 * How a digital input's electrical level maps to a logical 1.
 *
 * Shared by every device that reads switch-like inputs, so the wiring question
 * is answered the same way everywhere.
 */
enum PropInputMode {
	/** INPUT_PULLUP, closed-to-ground reads as 1. The usual wiring. */
	PropPullUpInverted,
	/** INPUT_PULLUP, raw level reported as-is. */
	PropPullUp,
	/** Plain INPUT, raw level as-is. Needs an external pulldown. */
	PropPlain,
	/** Plain INPUT, inverted. */
	PropPlainInverted,
};

/** True if `mode` wants the internal pullup enabled. */
inline bool propModeUsesPullUp(PropInputMode mode) {
	return mode == PropPullUpInverted || mode == PropPullUp;
}

/** True if `mode` inverts the raw level. */
inline bool propModeInverts(PropInputMode mode) {
	return mode == PropPullUpInverted || mode == PropPlainInverted;
}
