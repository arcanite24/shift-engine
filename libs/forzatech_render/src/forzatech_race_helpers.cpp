// Race route switching and 1:1 chevron driving-line ribbon builder for shift_forzatech_render.
#include "forzatech_race_helpers.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "forzatech_context_internal.h"
#include "forzatech_hud.h"
#include "forzatech_title_profile.h"
#include "race/owt.h"
#include "render/world_arena_swap_policy.h"
#include "shift/catalog/racing_catalog.h"
#include "showroom.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {

void sync_active_route(ShiftRenderContext& ctx, uint32_t track_id, uint32_t game_mode, double focus_x, double focus_z,
                       bool wait_prerace_route_stream) {
  if (!ctx.backend || !ctx.scene || ctx.showroom_mode || ctx.backend->kind() == world::WorldKind::kCircuit) return;
  int want_route = 0;
  if (game_mode != 17u && track_id != 0u && ctx.catalog) {
    if (const auto* trk = ctx.catalog->find_track(static_cast<int64_t>(track_id))) {
      want_route = trk->route_id;
    }
  }
  if (want_route == ctx.active_route) return;
  ctx.active_route = want_route;
  ctx.scene->cancel_async_world_stream();
  ctx.backend->set_active_route(want_route);
  ctx.world_life.set_active_route(want_route);
  if (ctx.hud) {
    std::vector<race::AiLinePoint> race_pts;
    if (want_route > 0) {
      race::AiLineFile line{};
      if (race::load_owt_route(ctx.vfs, want_route, ctx.active_world_name, "Ribbon_00", "", line, nullptr) &&
          line.points.size() >= 2u) {
        race_pts = std::move(line.points);
      }
    }
    ctx.hud->set_race_route(std::move(race_pts));
  }
  ctx.scene->request_async_world_stream(ctx.backend.get(), focus_x, focus_z, 0.0, 0.0, ctx.stream_radius_m);
  // Pre-race grid entry (want_route > 0, race_started == 0): wait for route chunks only on a
  // cold empty world. When an open world is already populated (> 64 chunks), let the async worker
  // swap in smoothly without stalling the render thread for 1.5-3.5 seconds.
  if (wait_prerace_route_stream && want_route > 0 && ctx.scene->world_chunk_count() <= 64u) {
    const auto t0 = std::chrono::steady_clock::now();
    const drive::Ground* g = nullptr;
    bool swapped = false;
    while (!swapped) {
      ctx.scene->poll_async_world_stream(g, &swapped);
      if (swapped) {
        ctx.world_static_only = false;
        ctx.has_sync_stream_focus = true;
        ctx.last_sync_stream_x = focus_x;
        ctx.last_sync_stream_z = focus_z;
        ctx.world_life.on_world_stream_swapped(*ctx.scene);
        break;
      }
      if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() >=
          carview::world_arena_swap::prerace_stream_wait_cap_ms(ctx.scene->is_async_world_streaming())) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
}

void apply_prime_route(ShiftRenderContext& ctx, std::string& want_world) {
  uint32_t track_id = 0u, game_mode = 17u;
  if (const size_t at = want_world.find('@'); at != std::string::npos) {
    (void)std::sscanf(want_world.c_str() + at + 1u, "%u:%u", &track_id, &game_mode);
    want_world.resize(at);
  }
  if (!ctx.backend || ctx.showroom_mode || ctx.backend->kind() == world::WorldKind::kCircuit || !ctx.catalog) return;
  int want_route = 0;
  if (game_mode != 17u && track_id != 0u) {
    if (const auto* trk = ctx.catalog->find_track(static_cast<int64_t>(track_id))) want_route = trk->route_id;
  }
  if (want_route == ctx.active_route) return;
  ctx.active_route = want_route;
  ctx.backend->set_active_route(want_route);
  ctx.world_life.set_active_route(want_route);
  ctx.has_sync_stream_focus = false;
}

}  // namespace shift::forzatech_render

const drive::Ground* ShiftRenderContext::poll_frame_world_stream(const ShiftFrameDesc& frame) {
  const drive::Ground* active_ground = backend ? backend->collision().ground() : nullptr;
  if (!backend || showroom_mode) {
    if (auto* sr = scene->showroom()) sr->set_world_ground(active_ground);
    return active_ground;
  }
  world_life.set_auth_world_oids((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS) != 0u);
  if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS) != 0u &&
      (!has_guest_hidden_oids || frame.hidden_world_oids_hash != last_hidden_world_oids_hash)) {
    auto hidden = std::make_shared<std::vector<uint32_t>>();
    if (frame.hidden_world_oids && frame.hidden_world_oid_count > 0u) {
      hidden->assign(frame.hidden_world_oids, frame.hidden_world_oids + frame.hidden_world_oid_count);
      std::sort(hidden->begin(), hidden->end());
      hidden->erase(std::unique(hidden->begin(), hidden->end()), hidden->end());
    }
    if (auto* sr = scene->showroom()) sr->set_guest_hidden_world_oids(*hidden);
    backend->set_guest_hidden_oids(std::move(hidden));
    has_guest_hidden_oids = true;
    last_hidden_world_oids_hash = frame.hidden_world_oids_hash;
  }
  if (backend->kind() == world::WorldKind::kCircuit) {
    if (auto* sr = scene->showroom()) sr->set_world_ground(active_ground);
    return active_ground;
  }
  double focus_x = frame.eye_d[0];
  double focus_z = frame.eye_d[2];
  double vel_x = 0.0, vel_z = 0.0;
  const ShiftGameplayPhase phase = shift::forzatech_render::resolve_gameplay_phase(frame, showroom_mode);
  if (frame.cars && frame.car_count > 0u && phase != SHIFT_GAMEPLAY_PHASE_CUTSCENE) {
    const double cx = frame.cars[0].position[0], cz = frame.cars[0].position[2];
    if (std::hypot(focus_x - cx, focus_z - cz) <= 30.0) {
      focus_x = cx;
      focus_z = cz;
      vel_x = double(frame.cars[0].velocity[0]);
      vel_z = double(frame.cars[0].velocity[2]);
    }
  }
  const bool wait_prerace_route = (frame.game_mode == 3u || frame.game_mode == 18u) && frame.race_started == 0u;
  shift::forzatech_render::sync_active_route(*this, frame.track_id, frame.game_mode, focus_x, focus_z,
                                             wait_prerace_route);
  scene->request_async_world_stream(backend.get(), focus_x, focus_z, vel_x, vel_z, stream_radius_m);
  const drive::Ground* stream_ground = nullptr;
  bool swapped = false;
  scene->poll_async_world_stream(stream_ground, &swapped);
  if (stream_ground) active_ground = stream_ground;
  if (swapped) {
    world_static_only = false;
    has_sync_stream_focus = true;
    last_sync_stream_x = focus_x;
    last_sync_stream_z = focus_z;
    world_life.on_world_stream_swapped(*scene);
  }
  if (auto* sr = scene->showroom()) sr->set_world_ground(active_ground);
  return active_ground;
}

namespace shift::forzatech_render {

namespace {

world::SkidVertex make_ribbon_vert(const std::array<float, 3>& p, const std::array<float, 3>& nrm, float u, float s,
                                   const float c[4]) {
  world::SkidVertex sv{};
  sv.pos = p;
  sv.normal = nrm;
  sv.uv = {u, s};
  sv.rgba = {uint8_t(std::clamp(c[0], 0.0f, 1.0f) * 255.0f), uint8_t(std::clamp(c[1], 0.0f, 1.0f) * 255.0f),
             uint8_t(std::clamp(c[2], 0.0f, 1.0f) * 255.0f), uint8_t(std::clamp(c[3], 0.0f, 1.0f) * 255.0f)};
  return sv;
}

std::array<float, 3> resolve_node_normal(const float raw_n[3]) {
  std::array<float, 3> nrm{raw_n[0], raw_n[1], raw_n[2]};
  const float nlen = std::sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
  if (std::isfinite(nlen) && nlen > 1e-4f) {
    nrm = {nrm[0] / nlen, nrm[1] / nlen, nrm[2] / nlen};
    if (nrm[1] < 0.0f) nrm = {-nrm[0], -nrm[1], -nrm[2]};
    return nrm;
  }
  return {0.0f, 1.0f, 0.0f};
}

}  // namespace

void build_driving_line_ribbon(const ShiftDrivingLineVertex* verts, uint32_t count,
                               std::vector<world::SkidVertex>& out) {
  out.clear();
  if (!verts || count < 2u) return;
  const uint32_t n = std::min(count, 256u);

  struct EdgePair {
    std::array<float, 3> l{};
    std::array<float, 3> r{};
    std::array<float, 3> norm{0.0f, 1.0f, 0.0f};
    float s = 0.0f;
    bool valid = false;
  };
  std::vector<EdgePair> edges(n);
  constexpr float kDefaultHalfW = 0.62f;
  // Guest SRaceLineNode::position already includes surface hover and WorldPropsOverlay adds 0.045m.
  constexpr float kLiftM = 0.0f;

  float running_s = 0.0f;
  for (uint32_t i = 0; i < n; ++i) {
    const auto& v = verts[i];
    if (!std::isfinite(v.position[0]) || !std::isfinite(v.position[1]) || !std::isfinite(v.position[2])) continue;
    if (i > 0u && edges[i - 1u].valid) {
      const float dx = v.position[0] - verts[i - 1u].position[0];
      const float dy = v.position[1] - verts[i - 1u].position[1];
      const float dz = v.position[2] - verts[i - 1u].position[2];
      const float seg = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (seg < 25.0f) running_s += seg;
    }
    const float s = (std::isfinite(v.arc_length_m) && v.arc_length_m > 0.0f) ? v.arc_length_m : running_s;
    const auto nrm = resolve_node_normal(v.normal);

    std::array<float, 3> hw{v.half_width[0], v.half_width[1], v.half_width[2]};
    const float hlen = std::sqrt(hw[0] * hw[0] + hw[1] * hw[1] + hw[2] * hw[2]);
    if (!std::isfinite(hlen) || hlen < 0.15f || hlen > 4.0f) {
      const uint32_t j0 = (i > 0u) ? (i - 1u) : i;
      const uint32_t j1 = (i + 1u < n) ? (i + 1u) : i;
      const float fx = verts[j1].position[0] - verts[j0].position[0];
      const float fz = verts[j1].position[2] - verts[j0].position[2];
      const float flen = std::sqrt(fx * fx + fz * fz);
      hw = (flen > 1e-4f) ? std::array<float, 3>{(fz / flen) * kDefaultHalfW, 0.0f, (-fx / flen) * kDefaultHalfW}
                          : std::array<float, 3>{kDefaultHalfW, 0.0f, 0.0f};
    }
    if (i > 0u) {
      const float fx = v.position[0] - verts[i - 1u].position[0];
      const float fz = v.position[2] - verts[i - 1u].position[2];
      if (hw[0] * fz + hw[2] * (-fx) < 0.0f) hw = {-hw[0], -hw[1], -hw[2]};
    }

    edges[i].l = {v.position[0] - hw[0] + nrm[0] * kLiftM, v.position[1] - hw[1] + nrm[1] * kLiftM,
                  v.position[2] - hw[2] + nrm[2] * kLiftM};
    edges[i].r = {v.position[0] + hw[0] + nrm[0] * kLiftM, v.position[1] + hw[1] + nrm[1] * kLiftM,
                  v.position[2] + hw[2] + nrm[2] * kLiftM};
    edges[i].norm = nrm;
    edges[i].s = s;
    edges[i].valid = true;

    if (i > 0u && edges[i - 1u].valid) {
      const float fx = v.position[0] - verts[i - 1u].position[0];
      const float fz = v.position[2] - verts[i - 1u].position[2];
      const float seg2 = fx * fx + fz * fz;
      if (seg2 > 1e-4f && seg2 < 225.0f) {
        if ((edges[i].l[0] - edges[i - 1u].l[0]) * fx + (edges[i].l[2] - edges[i - 1u].l[2]) * fz < 0.0f) {
          edges[i].l = edges[i - 1u].l;
        }
        if ((edges[i].r[0] - edges[i - 1u].r[0]) * fx + (edges[i].r[2] - edges[i - 1u].r[2]) * fz < 0.0f) {
          edges[i].r = edges[i - 1u].r;
        }
      }
    }
  }

  out.reserve(size_t(n - 1u) * 6u);
  for (uint32_t i = 0; i + 1u < n; ++i) {
    if (!edges[i].valid || !edges[i + 1u].valid) continue;
    const auto& a = verts[i];
    const auto& b = verts[i + 1u];
    if (a.color_rgba[3] < 0.01f && b.color_rgba[3] < 0.01f) continue;
    const float dx = b.position[0] - a.position[0];
    const float dy = b.position[1] - a.position[1];
    const float dz = b.position[2] - a.position[2];
    const float len2 = dx * dx + dy * dy + dz * dz;
    if (len2 < 0.0025f || len2 > 225.0f) continue;

    // Exact Showroom::set_world_overlay() Path A contract:
    // v0=al(-1), v1=ar(+1), v2=br(+1), v3=al(-1), v4=br(+1), v5=bl(-1).
    const auto al = make_ribbon_vert(edges[i].l, edges[i].norm, -1.0f, edges[i].s, a.color_rgba);
    const auto ar = make_ribbon_vert(edges[i].r, edges[i].norm, 1.0f, edges[i].s, a.color_rgba);
    const auto bl = make_ribbon_vert(edges[i + 1u].l, edges[i + 1u].norm, -1.0f, edges[i + 1u].s, b.color_rgba);
    const auto br = make_ribbon_vert(edges[i + 1u].r, edges[i + 1u].norm, 1.0f, edges[i + 1u].s, b.color_rgba);
    out.push_back(al);
    out.push_back(ar);
    out.push_back(br);
    out.push_back(al);
    out.push_back(br);
    out.push_back(bl);
  }
}

}  // namespace shift::forzatech_render
