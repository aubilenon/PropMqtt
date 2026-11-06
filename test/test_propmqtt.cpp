/**
 * Host-side tests for the parts of PropMqtt that are pure logic: the JSON
 * writer and the rollover-proof timing gates.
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
	testCooldown();
	testOneShot();
	printf("\n%d checks, %d failures\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
