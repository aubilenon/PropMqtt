#include "PropWriter.h"

PropWriter::PropWriter(char *buf, size_t cap, const PropRename *rename)
	: m_buf(buf), m_cap(cap), m_len(0), m_rename(rename), m_overflow(false), m_depth(0),
	  m_finished(false) {
	for (uint8_t i = 0; i < MaxDepth; i++) {
		m_needComma[i] = false;
	}
	if (m_cap) {
		m_buf[0] = '\0';
	}
	raw('{');
}

void PropWriter::raw(char c) {
	// Always leave room for the terminator.
	if (m_len + 1 >= m_cap) {
		m_overflow = true;
		return;
	}
	m_buf[m_len++] = c;
	m_buf[m_len] = '\0';
}

void PropWriter::raw(const char *s) {
	while (*s) {
		raw(*s++);
	}
}

void PropWriter::quoted(const char *s) {
	raw('"');
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		switch (c) {
			case '"': raw("\\\""); break;
			case '\\': raw("\\\\"); break;
			case '\n': raw("\\n"); break;
			case '\r': raw("\\r"); break;
			case '\t': raw("\\t"); break;
			default:
				if (c < 0x20) {
					char esc[7];
					snprintf(esc, sizeof(esc), "\\u%04x", c);
					raw(esc);
				} else {
					raw((char)c);
				}
				break;
		}
	}
	raw('"');
}

void PropWriter::key(const char *name) {
	if (m_depth < MaxDepth && m_needComma[m_depth]) {
		raw(',');
	}
	if (m_depth < MaxDepth) {
		m_needComma[m_depth] = true;
	}
	// Renames apply to top-level fields only. Nested keys are structural (layer
	// names and the like), not device field names.
	quoted(m_rename && m_depth == 0 ? m_rename->wire(name) : name);
	raw(':');
}

PropWriter &PropWriter::setSigned(const char *name, long long value) {
	key(name);
	char num[24];
	snprintf(num, sizeof(num), "%lld", value);
	raw(num);
	return *this;
}

PropWriter &PropWriter::setUnsigned(const char *name, unsigned long long value) {
	key(name);
	char num[24];
	snprintf(num, sizeof(num), "%llu", value);
	raw(num);
	return *this;
}

PropWriter &PropWriter::set(const char *name, bool value) {
	key(name);
	raw(value ? "true" : "false");
	return *this;
}

PropWriter &PropWriter::set(const char *name, const char *value) {
	key(name);
	if (value) {
		quoted(value);
	} else {
		raw("null");
	}
	return *this;
}

PropWriter &PropWriter::set(const char *name, float value, uint8_t decimals) {
	key(name);
	if (isnan(value) || isinf(value)) {
		// JSON has no NaN. Emitting null is honest; emitting 0 would be a lie.
		raw("null");
		return *this;
	}
	char num[24];
	snprintf(num, sizeof(num), "%.*f", (int)decimals, value);
	// Trim trailing zeros so {"angle":123.4} rather than {"angle":123.400}.
	if (strchr(num, '.')) {
		char *end = num + strlen(num) - 1;
		while (end > num && *end == '0') {
			*end-- = '\0';
		}
		if (end > num && *end == '.') {
			*end = '\0';
		}
	}
	raw(num);
	return *this;
}

PropWriter &PropWriter::beginObject(const char *name) {
	key(name);
	raw('{');
	if (m_depth + 1 < MaxDepth) {
		m_depth++;
		m_needComma[m_depth] = false;
	} else {
		// Too deep to track commas correctly; fail rather than emit bad JSON.
		m_overflow = true;
	}
	return *this;
}

PropWriter &PropWriter::endObject() {
	if (m_depth == 0) {
		m_overflow = true;  // unbalanced
		return *this;
	}
	raw('}');
	m_depth--;
	return *this;
}

size_t PropWriter::finish() {
	if (!m_finished) {
		if (m_depth != 0) {
			m_overflow = true;  // caller forgot an endObject()
		}
		raw('}');
		m_finished = true;
	}
	if (m_overflow) {
		return 0;
	}
	return m_len;
}
