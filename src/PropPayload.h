#pragma once
#include <ArduinoJson.h>

/**
 * Parse an inbound payload that may be either JSON or MessagePack.
 *
 * The format is chosen per message from the first byte, so senders can mix
 * formats freely and nothing needs configuring. The two cannot collide: a
 * JSON object starts with '{' (or whitespace), while a MessagePack map starts
 * with a fixmap (0x80-0x8f), map16 (0xde) or map32 (0xdf) byte, none of which
 * are legal at the start of JSON text.
 *
 * Only maps are routed to MessagePack, because every payload must be an
 * object anyway; anything else falls through to the JSON parser and is
 * rejected there.
 *
 * Either way the result is the same JsonDocument, so PropReader and every
 * handler are unaware of which format arrived.
 */
inline bool isMsgPackMap(const uint8_t *payload, size_t length) {
	if (length == 0) {
		return false;
	}
	uint8_t b = payload[0];
	return (b >= 0x80 && b <= 0x8f) || b == 0xde || b == 0xdf;
}

inline DeserializationError deserializePayload(JsonDocument &doc, const uint8_t *payload,
	size_t length) {
	if (isMsgPackMap(payload, length)) {
		return deserializeMsgPack(doc, payload, length);
	}
	return deserializeJson(doc, payload, length);
}
