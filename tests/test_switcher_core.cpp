/*
StreamBeast IRL - Core Unit Tests
Copyright (C) 2026 StreamBeast (https://streambeast.app)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "clip-player.hpp"
#include "obs-remote-core.hpp"
#include "switcher-core.hpp"

#include <cassert>
#include <iostream>
#include <set>
#include <string>
#include <vector>

using namespace streambeast;

static void test_url_and_key_extraction()
{
	assert(isStreamBeastSrtUrl("srt://srt.streambeast.app:8890?streamid=read:AbCdEf1234567890"));
	assert(isStreamBeastSrtUrl("SRT://srt.streambeast.app:8890?streamid=read:TestKey1234"));
	assert(isStreamBeastSrtUrl("srt://example.com:8890?streamid=read:TestKey1234"));
	assert(!isStreamBeastSrtUrl("rtmp://live.twitch.tv/app/live_12345"));
	assert(!isStreamBeastSrtUrl("C:/Videos/sample.mp4"));

	assert(extractStreamBeastKey("srt://srt.streambeast.app:8890?streamid=read:AbCdEf1234567890") ==
	       "AbCdEf1234567890");
	assert(extractStreamBeastKey(
		       "srt://srt.streambeast.app:8890?latency=200000&streamid=read%3AMyKey987654&mode=caller") ==
	       "MyKey987654");
	assert(extractStreamBeastKey("srt://srt.streambeast.app:8890?streamid=publish:PubKey123456") == "PubKey123456");
	assert(extractStreamBeastKey("srt://srt.streambeast.app:8890?streamid=read:bridge/NestedKey123") ==
	       "NestedKey123");
	assert(extractStreamBeastKey("BareStreamKey123456") == "BareStreamKey123456");
	assert(extractStreamBeastKey("read:BareStreamKey123456") == "BareStreamKey123456");
	assert(extractStreamBeastKey("rtmp://live.twitch.tv/app/live_12345").empty());
	assert(extractStreamBeastKey("short").empty());

	assert(normalizeApiBaseUrl("https://streambeast.app/") == "https://streambeast.app");
	assert(normalizeApiBaseUrl("  ") == "https://streambeast.app");
}

static void test_srt_ingest_regions()
{
	assert(srtIngestRegions().size() == 2);
	assert(std::string(findSrtIngestRegion("us-east").host) == "ny.streambeast.app");
	assert(std::string(findSrtIngestRegion("NY.streambeast.app").id) == "us-east");
	assert(std::string(findSrtIngestRegion("bogus").id) == "us-central");
	assert(std::string(
		       detectSrtIngestRegionFromUrl("srt://ny.streambeast.app:8890?streamid=read:Key12345678").id) ==
	       "us-east");
	assert(std::string(detectSrtIngestRegionFromUrl("srt://srt.streambeast.app:8890").id) == "us-central");

	const auto east = findSrtIngestRegion("us-east");
	assert(buildSrtServerUrl(east) == "srt://ny.streambeast.app:8890");
	assert(buildSrtReadUrl(east, "Key12345678") == "srt://ny.streambeast.app:8890?streamid=read:Key12345678");
	assert(buildSrtPublishUrl(east, "Key12345678") == "srt://ny.streambeast.app:8890?streamid=publish:Key12345678");
	assert(buildSrtReadUrl(east, "") == "srt://ny.streambeast.app:8890");
}

static SwitcherConfig defaultTestConfig()
{
	SwitcherConfig cfg;
	cfg.enabled = true;
	cfg.onlyWhenStreamingOrRecording = false;
	cfg.onlySwitchManagedScenes = true;
	cfg.autoReturnToLive = true;
	cfg.autoRestartMediaSource = true;
	cfg.useStreamBeastApi = true;
	cfg.mediaSourceName = "Phone Camera";
	cfg.liveSceneName = "IRL Live";
	cfg.fallbackSceneName = "BRB Offline";
	cfg.lowBitrateSceneName = "Low Signal";
	cfg.dropDelayMs = 4000;
	cfg.recoverDelayMs = 2500;
	cfg.lowBitrateKbps = 800;
	cfg.lowBitrateDelayMs = 5000;
	cfg.lowBitrateRecoverHysteresisKbps = 250;
	cfg.mediaRestartCooldownMs = 6000;
	return cfg;
}

static void test_drop_debounce_and_recovery()
{
	SrtSwitcherEngine engine;
	SwitcherConfig cfg = defaultTestConfig();

	SignalSnapshot snap;
	snap.currentSceneName = "IRL Live";
	snap.mediaSourceFound = true;
	snap.localMediaHealth = MediaHealth::Playing;
	snap.apiConfigured = true;
	snap.apiReachable = true;
	snap.apiIsLive = true;
	snap.apiBitrateKbps = 3500;
	snap.apiQuality = "excellent";

	// Healthy feed stays on Live
	snap.nowMs = 1000;
	auto d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "LIVE");

	// Signal drops -> should debounce for dropDelayMs (4000ms)
	snap.apiIsLive = false;
	snap.localMediaHealth = MediaHealth::Stalled;
	snap.nowMs = 2000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "DROPPING");
	assert(d.requestMediaRestart); // First restart attempt allowed immediately

	snap.nowMs = 5500; // 3500ms elapsed (< 4000ms)
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(!d.requestMediaRestart); // Cooldown 6000ms active

	snap.nowMs = 6000; // 4000ms elapsed -> switch to Fallback!
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "BRB Offline");
	assert(d.healthBadge == "OFFLINE");

	// Now on Fallback scene with "Close file when inactive" (localMediaHealth == Offline)
	// StreamBeast API says phone is live again -> should recover + request restart!
	snap.currentSceneName = "BRB Offline";
	snap.localMediaHealth = MediaHealth::Offline;
	snap.apiIsLive = true;
	snap.apiBitrateKbps = 3200;
	snap.apiQuality = "excellent";
	snap.nowMs = 9000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "RECOVERING");

	snap.nowMs = 11500; // 2500ms elapsed -> switch back to Live + restart media source!
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "IRL Live");
	assert(d.requestMediaRestart);
	assert(d.healthBadge == "LIVE");
}

static void test_low_bitrate_and_hysteresis()
{
	SrtSwitcherEngine engine;
	SwitcherConfig cfg = defaultTestConfig();

	SignalSnapshot snap;
	snap.currentSceneName = "IRL Live";
	snap.mediaSourceFound = true;
	snap.localMediaHealth = MediaHealth::Playing;
	snap.apiConfigured = true;
	snap.apiReachable = true;
	snap.apiIsLive = true;
	snap.apiBitrateKbps = 500; // < 800 kbps
	snap.apiQuality = "fair";

	snap.nowMs = 1000;
	auto d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "DEGRADED");

	snap.nowMs = 6000; // 5000ms elapsed -> switch to Low Signal
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "Low Signal");

	// Bitrate rises to 900 kbps (inside hysteresis band 800 + 250 = 1050) -> stays Low Signal
	snap.currentSceneName = "Low Signal";
	snap.apiBitrateKbps = 900;
	snap.nowMs = 10000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "DEGRADED");

	// Bitrate rises to 1200 kbps (>= 1050) -> recovers after recoverDelayMs (2500ms)
	snap.apiBitrateKbps = 1200;
	snap.apiQuality = "good";
	snap.nowMs = 11000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "RECOVERING");

	snap.nowMs = 13500;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "IRL Live");
	assert(d.healthBadge == "LIVE");
}

static void test_safety_guards_and_local_only_mode()
{
	SrtSwitcherEngine engine;
	SwitcherConfig cfg = defaultTestConfig();
	cfg.useStreamBeastApi = false;
	cfg.onlyWhenStreamingOrRecording = true;

	SignalSnapshot snap;
	snap.currentSceneName = "IRL Live";
	snap.mediaSourceFound = true;
	snap.localMediaHealth = MediaHealth::Error;
	snap.isStreamingOrRecording = false;
	snap.nowMs = 1000;

	// Not streaming/recording -> standby
	auto d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "STANDBY");

	// Start streaming, but user manually switched to "Intro" (unmanaged scene)
	snap.isStreamingOrRecording = true;
	snap.currentSceneName = "Intro";
	snap.nowMs = 2000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "STANDBY");

	// Switch to managed scene -> local-only error triggers fallback after dropDelayMs
	snap.currentSceneName = "IRL Live";
	snap.nowMs = 3000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());

	snap.nowMs = 7000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "BRB Offline");

	// Manual return mode: autoReturnToLive = false stays on Fallback even when Playing
	cfg.autoReturnToLive = false;
	snap.currentSceneName = "BRB Offline";
	snap.localMediaHealth = MediaHealth::Playing;
	snap.nowMs = 15000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "LIVE");
}

static void test_auto_switch_to_live_on_srt_start()
{
	SrtSwitcherEngine engine;
	SwitcherConfig cfg = defaultTestConfig();
	cfg.autoSwitchToLiveOnSrtStart = true;

	SignalSnapshot snap;
	snap.currentSceneName = "Starting Soon"; // Non-managed scene
	snap.mediaSourceFound = true;
	snap.localMediaHealth = MediaHealth::Offline; // Inactive scene closed media source
	snap.apiConfigured = true;
	snap.apiReachable = true;
	snap.apiIsLive = false;
	snap.nowMs = 1000;

	// While SRT is offline on Starting Soon -> stays STANDBY
	auto d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "STANDBY");

	// SRT goes live while on Starting Soon -> starts recoverDelayMs countdown to switch to Live
	snap.apiIsLive = true;
	snap.apiBitrateKbps = 4000;
	snap.apiQuality = "excellent";
	snap.nowMs = 2000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "RECOVERING");

	snap.nowMs = 4500; // 2500ms elapsed -> switches to Live + restarts closed media source
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "IRL Live");
	assert(d.requestMediaRestart);
	assert(d.healthBadge == "LIVE");

	// Once on Live, if streamer manually switches to "Desktop" while SRT is still live,
	// onlySwitchManagedScenes respects their manual scene switch
	snap.currentSceneName = "IRL Live";
	snap.localMediaHealth = MediaHealth::Playing;
	snap.nowMs = 5000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());

	snap.currentSceneName = "Desktop";
	snap.nowMs = 6000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "STANDBY");

	// SRT goes offline then comes back live (even with low initial ramp-up bitrate and stalled local source)
	// while sitting on another non-managed scene -> switches directly to Live scene
	snap.apiIsLive = false;
	snap.localMediaHealth = MediaHealth::Stalled;
	snap.nowMs = 7000;
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "STANDBY");

	cfg.recoverDelayMs = 50; // Minimum 0.05s delay
	snap.apiIsLive = true;
	snap.apiBitrateKbps = 400; // Initial ramp-up below lowBitrateKbps
	snap.apiQuality = "fair";
	snap.nowMs = 11000; // Past 6000ms restart cooldown from t=4500
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName.empty());
	assert(d.healthBadge == "RECOVERING");

	snap.nowMs = 11050; // 50ms elapsed -> switches directly to Live scene
	d = engine.evaluate(snap, cfg);
	assert(d.switchToSceneName == "IRL Live");
	assert(d.requestMediaRestart);
	assert(d.healthBadge == "LIVE");
}

static void test_default_config_minimum_timings_and_hybrid_off_by_default()
{
	SwitcherConfig defaults;
	assert(!defaults.useStreamBeastApi);
	assert(!defaults.hideWelcomeScreen);
	assert(defaults.autoSwitchToLiveOnSrtStart);
	assert(defaults.dropDelayMs == 50);
	assert(defaults.recoverDelayMs == 50);
	assert(defaults.lowBitrateDelayMs == 50);
	assert(defaults.mediaStallTimeoutMs == 1000);
	assert(defaults.mediaRestartCooldownMs == 2000);
}

static void test_random_clip_selector()
{
	assert(isSupportedVideoExtension("clip.mp4"));
	assert(isSupportedVideoExtension("C:\\Videos\\BRB\\Highlight.MKV"));
	assert(isSupportedVideoExtension("/home/user/clips/test.mov"));
	assert(isSupportedVideoExtension("/home/user/clips/test.webm"));
	assert(!isSupportedVideoExtension("notes.txt"));
	assert(!isSupportedVideoExtension("folder.mp4/readme"));
	assert(!isSupportedVideoExtension("noextension"));

	RandomClipSelector emptySelector(42);
	assert(emptySelector.pickNext(true).empty());
	assert(emptySelector.pickNext(false).empty());

	RandomClipSelector singleSelector(42);
	singleSelector.setClips({"only.mp4"});
	assert(singleSelector.clipCount() == 1);
	assert(singleSelector.pickNext(true) == "only.mp4");
	assert(singleSelector.pickNext(true) == "only.mp4");

	// Shuffle-bag mode: plays every clip once per round and never repeats back-to-back
	RandomClipSelector bagSelector(12345);
	const std::vector<std::string> clips = {"a.mp4", "b.mp4", "c.mp4", "d.mp4"};
	bagSelector.setClips(clips);
	assert(bagSelector.clipCount() == 4);

	std::string prev;
	for (int round = 0; round < 5; ++round) {
		std::set<std::string> seenInRound;
		for (size_t i = 0; i < clips.size(); ++i) {
			const std::string picked = bagSelector.pickNext(true);
			assert(!picked.empty());
			assert(picked != prev);
			seenInRound.insert(picked);
			prev = picked;
		}
		assert(seenInRound.size() == clips.size());
	}

	// Updating clips preserves remaining unplayed clips and avoids repeating prev
	const std::string prevBeforeUpdate = bagSelector.pickNext(true);
	bagSelector.setClips({"a.mp4", "b.mp4", "c.mp4", "d.mp4", "e.mp4"});
	assert(bagSelector.clipCount() == 5);
	const std::string nextAfterUpdate = bagSelector.pickNext(true);
	assert(!nextAfterUpdate.empty());
	assert(nextAfterUpdate != prevBeforeUpdate);

	// Pure random mode: still avoids immediate repeats when >1 clip exists
	RandomClipSelector randSelector(999);
	randSelector.setClips(clips);
	prev.clear();
	for (int i = 0; i < 30; ++i) {
		const std::string picked = randSelector.pickNext(false);
		assert(!picked.empty());
		assert(picked != prev);
		prev = picked;
	}
}

static void test_obs_remote_token_and_sse()
{
	const std::string sampleToken = "a1b2c3d4e5f60718293a4b5c6d7e8f901122334455667788";
	assert(extractObsRemoteToken(sampleToken) == sampleToken);
	assert(extractObsRemoteToken("  https://streambeast.app/overlay/obs-remote?token=" + sampleToken + "  ") ==
	       sampleToken);
	assert(extractObsRemoteToken("https://streambeast.app/overlay/obs-remote?foo=1&token=" + sampleToken +
				     "#hash") == sampleToken);
	assert(extractObsRemoteToken("too_short").empty());

	// Incremental SSE parsing across chunk boundaries
	SseEventParser parser;
	assert(parser.feed(": ping 12345\n\n").empty());

	auto ev1 = parser.feed("event: ready\ndata: {\"ok\":true}\n\nevent: obs_com");
	assert(ev1.size() == 1);
	assert(ev1[0].event == "ready");
	assert(ev1[0].data == "{\"ok\":true}");

	auto ev2 = parser.feed("mand\r\ndata: {\"requestType\":\"StartStream\",\"requestData\":{}}\r\n\r\n");
	assert(ev2.size() == 1);
	assert(ev2[0].event == "obs_command");
	assert(ev2[0].data == "{\"requestType\":\"StartStream\",\"requestData\":{}}");
}

static void test_oauth_callback_http_parser()
{
	// Valid callback with code and state
	auto ok = parseOAuthCallbackHttpRequest("GET /callback?code=abc123def456&state=0123456789abcdef HTTP/1.1\r\n"
						"Host: 127.0.0.1:54321\r\n\r\n");
	assert(ok.isCallbackPath);
	assert(ok.code == "abc123def456");
	assert(ok.state == "0123456789abcdef");
	assert(ok.error.empty());

	// Error callback with percent-encoded and '+' spaces in description
	auto denied = parseOAuthCallbackHttpRequest(
		"GET /callback?error=access_denied&error_description=User+cancelled%20login&state=xyz HTTP/1.1\r\n\r\n");
	assert(denied.isCallbackPath);
	assert(denied.code.empty());
	assert(denied.error == "access_denied");
	assert(denied.errorDescription == "User cancelled login");
	assert(denied.state == "xyz");

	// Non-callback path (e.g., browser favicon request)
	auto favicon = parseOAuthCallbackHttpRequest("GET /favicon.ico HTTP/1.1\r\n\r\n");
	assert(!favicon.isCallbackPath);

	// Non-GET request
	auto postReq = parseOAuthCallbackHttpRequest("POST /callback?code=123 HTTP/1.1\r\n\r\n");
	assert(!postReq.isCallbackPath);
}

int main()
{
	test_url_and_key_extraction();
	test_srt_ingest_regions();
	test_drop_debounce_and_recovery();
	test_low_bitrate_and_hysteresis();
	test_safety_guards_and_local_only_mode();
	test_auto_switch_to_live_on_srt_start();
	test_default_config_minimum_timings_and_hybrid_off_by_default();
	test_random_clip_selector();
	test_obs_remote_token_and_sse();
	test_oauth_callback_http_parser();
	std::cout << "All StreamBeast IRL core tests passed!\n";
	return 0;
}
