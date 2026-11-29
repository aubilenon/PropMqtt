/**
 * Host-side tests for the parts of PropMqtt that are pure logic: the JSON
 * writer, the reader's numeric conversions, and the rollover-proof timing
 * gates.
 *
 * Build and run with test/run.sh
 */
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Arduino.h"

uint32_t g_fakeMillis = 0;

#include "../src/Cooldown.h"
#include "../src/PropRename.h"
#include "../src/PropPayload.h"
#include "../src/PropReader.h"
#include "../src/PropWriter.h"

static int g_failures = 0;
static int g_checks = 0;

static void check(bool ok, const char *what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		printf("  FAIL: %s\n", what);
	}
}

static void checkEq(const char *got, const char *want, const char *what) {
	g_checks++;
	if (strcmp(got, want) != 0) {
		g_failures++;
		printf("  FAIL: %s\n        got  %s\n        want %s\n", what, got, want);
	}
}

// ---------------------------------------------------------------- writer ----

static void testWriter() {
	printf("writer\n");
	char buf[256];

	{
		PropWriter w(buf, sizeof(buf));
		w.set("state", (int32_t)1);
		check(w.finish() > 0, "simple int finishes");
		checkEq(buf, "{\"state\":1}", "single int field");
	}

	{
		PropWriter w(buf, sizeof(buf));
		w.set("angle", 123.4f, 2);
		w.set("magnet", "ok");
		check(w.finish() > 0, "two fields finish");
		checkEq(buf, "{\"angle\":123.4,\"magnet\":\"ok\"}", "float trims zeros, string quoted");
	}

	{
		// A float that needs no decimals at all should not emit a bare "123."
		PropWriter w(buf, sizeof(buf));
		w.set("angle", 123.0f, 2);
		w.finish();
		checkEq(buf, "{\"angle\":123}", "whole float drops the decimal point");
	}

	{
		PropWriter w(buf, sizeof(buf));
		w.set("online", true);
		w.set("stale", false);
		w.finish();
		checkEq(buf, "{\"online\":true,\"stale\":false}", "bools");
	}

	{
		PropWriter w(buf, sizeof(buf));
		w.set("note", "he said \"hi\"\n\tand left\\");
		w.finish();
		checkEq(buf, "{\"note\":\"he said \\\"hi\\\"\\n\\tand left\\\\\"}", "string escaping");
	}

	{
		PropWriter w(buf, sizeof(buf));
		w.set("angle", 1.0f);
		w.beginObject("sparkle");
		w.set("hue", (int32_t)120);
		w.set("rate", 0.5f, 2);
		w.endObject();
		w.set("tail", (int32_t)7);
		check(w.finish() > 0, "nested finishes");
		checkEq(buf, "{\"angle\":1,\"sparkle\":{\"hue\":120,\"rate\":0.5},\"tail\":7}",
		        "nested object with siblings on both sides");
	}

	{
		// An empty object is still valid JSON, which matters because
		// writeState() on a device with nothing to say must not emit garbage.
		PropWriter w(buf, sizeof(buf));
		check(w.finish() == 2, "empty object length");
		checkEq(buf, "{}", "empty object");
	}

	{
		// Overflow must refuse to finish rather than emit truncated JSON that
		// every subscriber would then fail to parse.
		char tiny[12];
		PropWriter w(tiny, sizeof(tiny));
		w.set("averylongfieldname", (int32_t)1234567);
		check(w.overflowed(), "overflow detected");
		check(w.finish() == 0, "overflowed writer refuses to finish");
	}

	{
		// Forgetting endObject() is a bug; it must not produce invalid JSON.
		PropWriter w(buf, sizeof(buf));
		w.beginObject("layer");
		w.set("hue", (int32_t)1);
		check(w.finish() == 0, "unbalanced nesting refuses to finish");
	}

	{
		PropRename rename;
		rename.add("state", "position");
		PropWriter w(buf, sizeof(buf), &rename);
		w.set("state", (int32_t)1);
		w.set("other", (int32_t)2);
		w.finish();
		checkEq(buf, "{\"position\":1,\"other\":2}", "rename applies to mapped field only");
	}

	{
		// Renames are device field names, so they must not rewrite structural
		// nested keys that happen to collide.
		PropRename rename;
		rename.add("hue", "color");
		PropWriter w(buf, sizeof(buf), &rename);
		w.beginObject("sparkle");
		w.set("hue", (int32_t)120);
		w.endObject();
		w.finish();
		checkEq(buf, "{\"sparkle\":{\"hue\":120}}", "rename does not reach into nested keys");
	}
}

// ---------------------------------------------------------------- reader ----

// Parses one {"t": <json>} message and hands back its reader. The document is
// static so the reader's view stays valid until the next call.
static PropReader readT(const char *json) {
	static JsonDocument doc;
	char buf[96];
	snprintf(buf, sizeof(buf), "{\"t\":%s}", json);
	doc.clear();
	deserializeJson(doc, buf);
	return PropReader(doc.as<JsonVariantConst>());
}

static void testReader() {
	printf("reader\n");

	// getInt: in range is unchanged.
	check(readT("2147483647").getInt("t") == 2147483647, "getInt max int32");
	check(readT("-2147483648").getInt("t") == INT32_MIN, "getInt min int32");
	check(readT("-1").getInt("t") == -1, "getInt negative");

	// getInt: out of range wraps like a C++ cast instead of reading as 0.
	check(readT("2147483648").getInt("t") == INT32_MIN, "getInt 2^31 wraps to min");
	check(readT("3000000000").getInt("t") == -1294967296, "getInt 3e9 wraps");
	check(readT("4294967296").getInt("t") == 0, "getInt 2^32 wraps to 0");
	check(readT("4294967297").getInt("t") == 1, "getInt 2^32+1 wraps to 1");
	check(readT("3e9").getInt("t") == -1294967296, "getInt float-form 3e9 wraps");
	check(readT("12.9").getInt("t") == 12, "getInt truncates fraction");
	check(readT("-12.9").getInt("t") == -12, "getInt truncates negative fraction");

	// A wrapped clock still gives correct elapsed time with unsigned math.
	{
		int32_t then = readT("2147483000").getInt("t");
		int32_t now = readT("2147484000").getInt("t");
		check((uint32_t)now - (uint32_t)then == 1000, "wrapped getInt clock subtracts correctly");
	}

	// getUint: exact up to 2^32-1, then wraps like a C++ cast.
	check(readT("0").getUint("t") == 0u, "getUint zero");
	check(readT("3000000000").getUint("t") == 3000000000u, "getUint 3e9 exact");
	check(readT("4294967295").getUint("t") == UINT32_MAX, "getUint max uint32");
	check(readT("4294967296").getUint("t") == 0u, "getUint 2^32 wraps to 0");
	check(readT("4294967297").getUint("t") == 1u, "getUint 2^32+1 wraps to 1");
	check(readT("-1").getUint("t") == UINT32_MAX, "getUint -1 wraps to max");
	check(readT("3e9").getUint("t") == 3000000000u, "getUint float-form 3e9");
	check(readT("12.9").getUint("t") == 12u, "getUint truncates fraction");
	check(readT("1").getUint("missing", 7) == 7u, "getUint default when absent");

	// getInt64: exact well past 32 bits.
	check(readT("3000000000").getInt64("t") == 3000000000LL, "getInt64 3e9");
	check(readT("4294967296").getInt64("t") == 4294967296LL, "getInt64 2^32");
	check(readT("9007199254740993").getInt64("t") == 9007199254740993LL,
		"getInt64 exact beyond double precision");
	check(readT("9223372036854775807").getInt64("t") == INT64_MAX, "getInt64 max");
	check(readT("-3000000000").getInt64("t") == -3000000000LL, "getInt64 negative");
	check(readT("3e9").getInt64("t") == 3000000000LL, "getInt64 float-form 3e9");
	check(readT("1e20").getInt64("t") == 0, "getInt64 beyond int64 reads 0");

	// Defaults.
	check(readT("1").getInt("missing", 7) == 7, "getInt default when absent");
	check(readT("1").getInt64("missing", 7) == 7, "getInt64 default when absent");
	check(readT("null").getInt64("t", 7) == 7, "getInt64 default when null");
}

// --------------------------------------------------------------- payload ----

// Parses raw bytes through the same entry point PropNode uses.
static JsonDocument g_payloadDoc;
static bool parse(const void *bytes, size_t n) {
	g_payloadDoc.clear();
	return !deserializePayload(g_payloadDoc, (const uint8_t *)bytes, n);
}
static PropReader payloadReader() { return PropReader(g_payloadDoc.as<JsonVariantConst>()); }

static void testPayload() {
	printf("payload\n");

	// JSON still works, with and without leading whitespace.
	{
		const char *j = "{\"t\":3000000000,\"name\":\"door\"}";
		check(parse(j, strlen(j)), "JSON parses");
		check(payloadReader().getUint("t") == 3000000000u, "JSON uint field");
		checkEq(payloadReader().getString("name"), "door", "JSON string field");
		const char *ws = " \n{\"a\":1}";
		check(parse(ws, strlen(ws)) && payloadReader().getInt("a") == 1, "JSON with leading whitespace");
	}

	// MessagePack fixmap: {"t": uint32 3000000000, "on": true, "f": float32 1.5}
	{
		const uint8_t m[] = {0x83, 0xa1, 't', 0xce, 0xb2, 0xd0, 0x5e, 0x00, 0xa2, 'o', 'n', 0xc3,
			0xa1, 'f', 0xca, 0x3f, 0xc0, 0x00, 0x00};
		check(parse(m, sizeof(m)), "msgpack fixmap parses");
		PropReader r = payloadReader();
		check(r.getUint("t") == 3000000000u, "msgpack uint32 field");
		check(r.getInt64("t") == 3000000000LL, "msgpack uint32 via getInt64");
		check(r.getBool("on"), "msgpack bool field");
		check(r.getFloat("f") == 1.5f, "msgpack float field");
	}

	// MessagePack map16 header, nested object.
	{
		const uint8_t m[] = {0xde, 0x00, 0x01, 0xa5, 'l', 'a', 'y', 'e', 'r', 0x81, 0xa1, 'r', 0xcc, 0xff};
		check(parse(m, sizeof(m)), "msgpack map16 parses");
		check(payloadReader().object("layer").getInt("r") == 255, "msgpack nested object");
	}

	// Binary field: {"px": bin8 [10, 20, 30]}
	{
		const uint8_t m[] = {0x81, 0xa2, 'p', 'x', 0xc4, 0x03, 10, 20, 30};
		check(parse(m, sizeof(m)), "msgpack binary parses");
		size_t n = 99;
		const uint8_t *px = payloadReader().getBinary("px", n);
		check(px && n == 3 && px[0] == 10 && px[1] == 20 && px[2] == 30, "getBinary bytes");
	}

	// A full 117-LED frame as bin8 (351 bytes) round-trips intact.
	{
		const size_t Px = 117 * 3;
		uint8_t m[1 + 3 + 3 + Px];  // map header, "px" key, bin16 header, pixels
		size_t i = 0;
		m[i++] = 0x81;
		m[i++] = 0xa2;
		m[i++] = 'p';
		m[i++] = 'x';
		m[i++] = 0xc5;  // bin16, since 351 > 255
		m[i++] = Px >> 8;
		m[i++] = Px & 0xff;
		for (size_t k = 0; k < Px; k++) {
			m[i++] = (uint8_t)(k * 7);
		}
		check(parse(m, sizeof(m)), "117-LED frame parses");
		size_t n = 0;
		const uint8_t *px = payloadReader().getBinary("px", n);
		bool same = px && n == Px;
		for (size_t k = 0; same && k < Px; k++) {
			same = px[k] == (uint8_t)(k * 7);
		}
		check(same, "117-LED frame bytes intact");
	}

	// getBinary on absent, non-binary, and JSON fields.
	{
		const uint8_t m[] = {0x81, 0xa1, 's', 0xa2, 'h', 'i'};
		parse(m, sizeof(m));
		size_t n = 99;
		check(payloadReader().getBinary("s", n) == nullptr && n == 0, "getBinary on string is null");
		n = 99;
		check(payloadReader().getBinary("missing", n) == nullptr && n == 0, "getBinary absent is null");
		const char *j = "{\"px\":\"abc\"}";
		parse(j, strlen(j));
		n = 99;
		check(payloadReader().getBinary("px", n) == nullptr && n == 0, "getBinary on JSON is null");
	}

	// Format detection.
	{
		const uint8_t fix[] = {0x80}, m16[] = {0xde}, m32[] = {0xdf}, arr[] = {0x90}, json[] = {'{'};
		check(isMsgPackMap(fix, 1) && isMsgPackMap(m16, 1) && isMsgPackMap(m32, 1),
			"map headers detected as msgpack");
		check(!isMsgPackMap(arr, 1) && !isMsgPackMap(json, 1) && !isMsgPackMap(json, 0),
			"array, JSON and empty not detected as msgpack");
	}

	// Truncated msgpack is an error, not a partial document.
	{
		const uint8_t m[] = {0x82, 0xa1, 'a', 0x01, 0xa1};
		check(!parse(m, sizeof(m)), "truncated msgpack rejected");
	}
}

// ---------------------------------------------------------------- timing ----

static void testCooldown() {
	printf("cooldown\n");

	{
		setMillis(1000);
		Cooldown c;
		c.begin();
		check(c.ready(), "fresh cooldown is ready");
		c.start(50);
		check(!c.ready(), "blocked immediately after start");
		advanceMillis(49);
		check(!c.ready(), "still blocked at 49ms");
		advanceMillis(1);
		check(c.ready(), "ready at 50ms");
	}

	{
		// The bug this whole class exists to prevent: a gate that is polled but
		// never re-armed for longer than 2^31 ms. The naive form latches shut
		// here for another 24.85 days.
		setMillis(0);
		Cooldown c;
		c.begin();
		bool everFailed = false;
		// Walk 60 simulated days in 6-hour steps, polling as loop() would.
		const uint32_t sixHours = 6UL * 60 * 60 * 1000;
		for (uint32_t step = 0; step < 240; step++) {
			advanceMillis(sixHours);
			if (!c.ready()) {
				everFailed = true;
			}
		}
		check(!everFailed, "idle gate stays ready across 60 simulated days");
	}

	{
		// Rollover while armed.
		setMillis(0xFFFFFFF0);
		Cooldown c;
		c.begin();
		c.start(100);
		check(!c.ready(), "armed just before rollover");
		advanceMillis(50);  // now past wrap
		check(!c.ready(), "still armed across the wrap");
		advanceMillis(50);
		check(c.ready(), "fires correctly after the wrap");
	}

	{
		// Rollover while idle, which is the stale-anchor case at the boundary.
		setMillis(0xFFFFFF00);
		Cooldown c;
		c.begin();
		for (int i = 0; i < 20; i++) {
			advanceMillis(100);
			check(c.ready(), "idle gate ready stepping across the wrap");
		}
	}
}

static void testOneShot() {
	printf("oneshot\n");

	setMillis(5000);
	OneShot s;
	check(!s.armed(), "starts disarmed");
	check(!s.fired(), "disarmed never fires");

	s.arm(200);
	check(s.armed(), "armed");
	check(!s.fired(), "does not fire early");
	advanceMillis(200);
	check(s.fired(), "fires at the deadline");
	check(!s.fired(), "fires exactly once");
	check(!s.armed(), "disarmed after firing");

	// Re-arming mid-flight must move the deadline, not stack up two firings.
	s.arm(100);
	advanceMillis(50);
	s.arm(100);
	advanceMillis(50);
	check(!s.fired(), "re-arm pushes the deadline out");
	advanceMillis(50);
	check(s.fired(), "fires once from the re-armed deadline");

	// Arming across the wrap.
	setMillis(0xFFFFFFC0);
	s.arm(100);
	advanceMillis(99);
	check(!s.fired(), "armed across the wrap does not fire early");
	advanceMillis(1);
	check(s.fired(), "fires across the wrap");
}

int main() {
	testWriter();
	testReader();
	testPayload();
	testCooldown();
	testOneShot();
	printf("\n%d checks, %d failures\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
