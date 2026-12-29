// Unit and negative-control tests for SessionLedger, LockFreePcmRing (10 s stereo wrap-around),
// Render ABI v28 missing/fallback ledger, and Audio ABI v10 missing-cue + PCM ringbuffer.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "forzatech_audio_session.h"
#include "forzatech_session_ledger.h"
#include "shift/core/session_ledger.h"
#include "shift/forzatech_audio_api.h"
#include "shift/forzatech_render_api.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

void test_session_ledger_dedup_overflow_and_disable() {
  shift::core::SessionLedger ledger;
  const float pos1[3] = {10.0f, 2.0f, -30.0f};
  const float pos2[3] = {45.0f, 3.0f, 80.0f};

  // Negative control: disabled ledger records nothing (0 ns fast path).
  check(!ledger.enabled(), "SessionLedger starts disabled");
  ledger.record(SHIFT_MISSING_TEXTURE, "world/road_01.xds", "missing", 10u, pos1, 101);
  std::vector<shift::core::SessionLedgerEntry> out;
  check(ledger.drain(out, 16u) == 0u && ledger.unique_count() == 0u,
        "NC: disabled SessionLedger discards all events without storing");

  // Enable and verify deduplication + frame/position tracking + incremental drain.
  ledger.set_enabled(true);
  ledger.record(SHIFT_MISSING_TEXTURE, "world/road_01.xds", "missing_vfs", 10u, pos1, 101);
  ledger.record(SHIFT_MISSING_TEXTURE, "world/road_01.xds", "ignored_second_detail", 25u, pos2, 202);
  ledger.record(SHIFT_MISSING_UI4_TEXTURE, "ui/badge_01.xds", "missing_ui4", 30u, pos2, 202);
  check(ledger.unique_count() == 2u, "SessionLedger deduplicates identical (category, key) pairs");

  check(ledger.drain(out, 16u) == 2u, "First drain returns both dirty entries");
  check(out[0].category == SHIFT_MISSING_TEXTURE && out[0].count == 2u && out[0].first_frame == 10u &&
            out[0].last_frame == 25u && out[0].car_id == 202 && std::fabs(out[0].world_pos[0] - 45.0f) < 1e-4f &&
            std::string(out[0].key) == "world/road_01.xds" && std::string(out[0].detail) == "missing_vfs",
        "Deduplicated entry preserves count, first/last frame, latest pose, and initial detail");
  check(ledger.drain(out, 16u) == 0u, "Second drain without new misses returns 0 entries");

  // Re-hitting an already-drained key marks it dirty again with incremented total count.
  ledger.record(SHIFT_MISSING_TEXTURE, "world/road_01.xds", "", 40u, pos1, 303);
  check(ledger.drain(out, 16u) == 1u && out[0].count == 3u && out[0].last_frame == 40u,
        "Re-hit key re-appears on next drain with incremented count");

  // Overflow protection beyond kMaxUniqueEntries (4096).
  ledger.clear();
  for (size_t i = 0; i < shift::core::SessionLedger::kMaxUniqueEntries + 25u; ++i) {
    ledger.record(SHIFT_MISSING_WORLD_ASSET, "asset_" + std::to_string(i), "miss", uint64_t(i + 1u));
  }
  check(ledger.unique_count() == shift::core::SessionLedger::kMaxUniqueEntries && ledger.dropped_overflow() == 25u,
        "SessionLedger caps unique entries at 4096 and tracks dropped_overflow=25");

  // Disabling stops further recording.
  ledger.set_enabled(false);
  ledger.clear();
  ledger.record(SHIFT_MISSING_UI4_OPCODE, "ui4:opcode_99", "bad", 99u);
  check(ledger.unique_count() == 0u, "NC: disabling SessionLedger halts new entries");
}

void test_pcm_ringbuffer_wraparound_and_chronology() {
  // Verify exact 10-second default capacity = 480,000 stereo frames @ 48 kHz.
  static_assert(shift::forzatech_audio::LockFreePcmRing::kCapacityFrames == 480000u,
                "Audio PCM ring must hold 10 s @ 48 kHz");

  // Use a compact 1000-frame ring to test multi-wrap chronology deterministically.
  shift::forzatech_audio::LockFreePcmRing ring(1000u);
  std::vector<float> scratch(2000u, -1.0f);
  uint32_t sr = 0u;
  // Negative control: disabled ring ignores pushes and copies 0 frames.
  std::vector<float> block(256u * 2u, 0.5f);
  ring.push_stereo(block.data(), 256u);
  check(ring.copy_recent(scratch.data(), 1000u, &sr) == 0u && sr == 48000u,
        "NC: disabled PCM ring ignores pushes and reports 0 frames");

  ring.set_recording(true, 48000u);
  // Push 2345 unique frames in uneven chunks so the 1000-frame ring wraps > 2x.
  const uint32_t total_frames = 2345u;
  uint32_t pushed = 0u;
  const uint32_t chunks[] = {128u, 333u, 512u, 77u, 409u, 886u};
  for (uint32_t c : chunks) {
    std::vector<float> lr(size_t(c) * 2u);
    for (uint32_t i = 0; i < c; ++i) {
      const float idx = float(pushed + i);
      lr[size_t(i) * 2u] = idx;
      lr[size_t(i) * 2u + 1u] = -idx;
    }
    ring.push_stereo(lr.data(), c);
    pushed += c;
  }
  check(pushed == total_frames, "Test pushed exact 2345 frames");

  // Full copy must return exact oldest->newest last 1000 frames: [1345 .. 2344].
  const uint32_t got = ring.copy_recent(scratch.data(), 1000u, &sr);
  bool exact = (got == 1000u && sr == 48000u);
  for (uint32_t i = 0; i < got && exact; ++i) {
    const float expect = float(total_frames - 1000u + i);
    if (std::fabs(scratch[size_t(i) * 2u] - expect) > 1e-5f ||
        std::fabs(scratch[size_t(i) * 2u + 1u] + expect) > 1e-5f) {
      exact = false;
    }
  }
  check(exact, "PCM ring wrap-around returns exact chronological oldest->newest stereo frames");

  // Partial tail request (last 200 frames): [2145 .. 2344].
  std::vector<float> tail(200u * 2u, 0.0f);
  const uint32_t got_tail = ring.copy_recent(tail.data(), 200u, &sr);
  check(got_tail == 200u && std::fabs(tail[0] - 2145.0f) < 1e-5f && std::fabs(tail[398] - 2344.0f) < 1e-5f,
        "PCM ring partial tail copy returns exact newest 200 frames");

  // Toggle off & back on resets epoch cleanly without exposing pre-epoch frames.
  ring.set_recording(false, 48000u);
  ring.set_recording(true, 48000u);
  check(ring.copy_recent(scratch.data(), 1000u, &sr) == 0u,
        "Re-enabling PCM ring advances epoch_start cleanly to 0 frames");

  // Full 10-second 480,000-frame production ring allocation + single-wrap smoke check.
  shift::forzatech_audio::LockFreePcmRing prod_ring;
  prod_ring.set_recording(true, 48000u);
  std::vector<float> chunk1s(48000u * 2u, 0.0f);
  for (int sec = 0; sec < 12; ++sec) {
    std::fill(chunk1s.begin(), chunk1s.end(), float(sec + 1));
    prod_ring.push_stereo(chunk1s.data(), 48000u);
  }
  std::vector<float> out10s(480000u * 2u, 0.0f);
  const uint32_t got10s = prod_ring.copy_recent(out10s.data(), 480000u, &sr);
  check(got10s == 480000u && sr == 48000u && std::fabs(out10s[0] - 3.0f) < 1e-5f &&
            std::fabs(out10s[size_t(480000u - 1u) * 2u] - 12.0f) < 1e-5f,
        "Production 10 s (480,000-frame) ring wraps cleanly keeping seconds 3..12");
}

void test_render_abi_v28_and_audio_abi_v10_session_drain() {
  static_assert(SHIFT_FORZATECH_RENDER_ABI_VERSION == 29u, "Render ABI must be v29");
  static_assert(SHIFT_FORZATECH_AUDIO_ABI_VERSION == 10u, "Audio ABI must be v10");
  static_assert(sizeof(ShiftMissingEvent) == sizeof(ShiftAudioMissingEvent),
                "Render and Audio Shift*MissingEvent POD layouts must match");

  // Test Render ABI v28 session ledger helpers + C exports (without requiring live Vulkan device).
  auto* fake_rctx = reinterpret_cast<ShiftRenderContext*>(uintptr_t(0x1));
  shift_render_set_session_recording(nullptr, 1u);  // Null safety NC
  shift_render_set_session_recording(fake_rctx, 1u);
  const float rpos[3] = {100.0f, 5.0f, -250.0f};
  shift::core::render_session_ledger().set_frame_context(777u, rpos, 42);
  shift::forzatech_render::record_render_session_event(SHIFT_MISSING_TEXTURE, "world/missing_sign.xds",
                                                       "injected_missing_tex");
  shift::forzatech_render::record_render_session_event(SHIFT_MISSING_UI4_TEXTURE, "ui/missing_gauge.xds",
                                                       "injected_missing_ui4");
  shift::forzatech_render::record_render_session_event(SHIFT_MISSING_UI4_OPCODE, "ui4:opcode_255",
                                                       "injected_bad_opcode");
  ShiftMissingEvent revents[8]{};
  const uint32_t rn = shift_render_drain_missing_events(fake_rctx, revents, 8u);
  check(rn == 3u && revents[0].category == SHIFT_MISSING_TEXTURE &&
            std::string(revents[0].key) == "world/missing_sign.xds" && revents[0].first_frame == 777u &&
            revents[0].car_id == 42 && revents[1].category == SHIFT_MISSING_UI4_TEXTURE &&
            std::string(revents[1].key) == "ui/missing_gauge.xds" && revents[2].category == SHIFT_MISSING_UI4_OPCODE,
        "Render ABI v28 drains injected missing texture, UI4 texture, and UI4 opcode events");
  check(shift_render_drain_missing_events(fake_rctx, revents, 8u) == 0u, "Render ABI v28 second drain is empty");
  shift_render_set_session_recording(fake_rctx, 0u);

  // Test real Audio ABI v10 ShiftAudioContext creation, recording toggle, drain, and PCM ring API.
  ShiftAudioContext* actx = nullptr;
  char err[256]{};
  check(shift_audio_create(9u, &actx, err, sizeof(err)) == -2 && actx == nullptr,
        "NC: Audio ABI v10 rejects legacy ABI v9 version");
  check(shift_audio_create(SHIFT_FORZATECH_AUDIO_ABI_VERSION, &actx, err, sizeof(err)) == 0 && actx != nullptr,
        "Audio ABI v10 creates ShiftAudioContext cleanly");

  shift_audio_set_session_recording(actx, 1u);
  const float apos[3] = {-12.0f, 1.5f, 340.0f};
  shift::core::audio_session_ledger().set_frame_context(900u, apos, 7);
  shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_MISSING_FEV_EVENT, "UI/Missing_Click",
                                                     "injected_missing_fev");
  shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_MISSING_XMA_MUSIC, "music/missing_track.xma",
                                                     "injected_missing_xma");
  ShiftAudioMissingEvent aevents[8]{};
  const uint32_t an = shift_audio_drain_missing_events(actx, aevents, 8u);
  check(an == 2u && aevents[0].category == SHIFT_AUDIO_MISSING_FEV_EVENT &&
            std::string(aevents[0].key) == "UI/Missing_Click" && aevents[0].first_frame == 900u &&
            aevents[1].category == SHIFT_AUDIO_MISSING_XMA_MUSIC &&
            std::string(aevents[1].key) == "music/missing_track.xma",
        "Audio ABI v10 drains injected missing .fev and .xma events");
  uint32_t sr = 0u;
  float pcm_out[64]{};
  check(shift_audio_copy_recent_pcm(actx, pcm_out, 32u, &sr) == 0u && sr == 48000u,
        "Audio ABI v10 copy_recent_pcm returns 0 before render blocks");
  shift_audio_set_session_recording(actx, 0u);
  shift_audio_destroy(actx);
}

}  // namespace

int main() {
  test_session_ledger_dedup_overflow_and_disable();
  test_pcm_ringbuffer_wraparound_and_chronology();
  test_render_abi_v28_and_audio_abi_v10_session_drain();
  if (g_failures != 0) {
    std::fprintf(stderr, "session_recorder_tests: %d FAILED\n", g_failures);
    return 1;
  }
  std::printf("session_recorder_tests: ALL PASSED\n");
  return 0;
}
