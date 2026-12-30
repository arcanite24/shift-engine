#include "forzatech_particle_reconcile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "drive/vehicle.h"
#include "world/vfx_composites.h"

namespace shift::forzatech_render {
namespace {

struct KeyedSprite {
  float dist2 = 0.0f;
  world::ParticleSprite sprite;
};

std::string normalize_effect_key(const char* raw, size_t max_len) {
  if (!raw) return {};
  size_t len = 0u;
  while (len < max_len && raw[len] != '\0') ++len;
  std::string out(raw, len);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (const size_t slash = out.find_last_of("/\\"); slash != std::string::npos) {
    out = out.substr(slash + 1u);
  }
  constexpr std::string_view kXml = ".xml";
  if (out.size() > kXml.size() && out.compare(out.size() - kXml.size(), kXml.size(), kXml) == 0) {
    out.resize(out.size() - kXml.size());
  }
  return out;
}

const world::ParticleEffectDef* lookup_effect_or_composite(const world::ParticleLibrary& lib, const std::string& key) {
  if (key.empty()) return nullptr;
  if (const auto* def = lib.find_effect(key)) return def;
  for (const std::string& sub : world::resolve_composite_effect(&lib, key)) {
    if (const auto* cdef = lib.find_effect(sub)) return cdef;
  }
  return nullptr;
}

// Retail CParticleSystemManagerNew::CreateUniqueEmitter formats cloned runtime emitter keys as
// "%s%d" using a monotonic ID (e.g. "AMB_Ground_Flare23", "AMB_Ground_Flare_Initial_Glow25",
// "AMB_Ground_Flare_128", "Backfire17"). Always try exact XML names first so real numbered XMLs
// ("dust1", "amb_ground_flare_1") never collide, then strip trailing digits right-to-left.
const world::ParticleEffectDef* resolve_guest_effect_def(const world::ParticleLibrary& lib, const std::string& key) {
  if (const auto* exact = lookup_effect_or_composite(lib, key)) return exact;
  std::string cand = key;
  while (cand.size() > 1u && std::isdigit(static_cast<unsigned char>(cand.back())) != 0) {
    cand.pop_back();
    if (const auto* def = lookup_effect_or_composite(lib, cand)) return def;
  }
  return nullptr;
}

uint16_t intern_tex_slot(const std::string& tex_name, std::unordered_map<std::string, uint16_t>& slot_map,
                         std::vector<std::string>& used_textures) {
  if (tex_name.empty()) return 0u;
  if (const auto it = slot_map.find(tex_name); it != slot_map.end()) return it->second;
  const uint16_t slot = uint16_t(used_textures.size() + 1u);
  used_textures.push_back(tex_name);
  slot_map.emplace(tex_name, slot);
  return slot;
}

bool finite3(const float v[3]) {
  return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

std::array<float, 3> xform_local_pos(const float p[3], const float m[16]) {
  return {
      p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12],
      p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13],
      p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14],
  };
}

std::array<float, 3> xform_local_vec(const float v[3], const float m[16]) {
  return {
      v[0] * m[0] + v[1] * m[4] + v[2] * m[8],
      v[0] * m[1] + v[1] * m[5] + v[2] * m[9],
      v[0] * m[2] + v[1] * m[6] + v[2] * m[10],
  };
}

std::array<float, 4> eval_retail_rgba(const world::ParticleEffectDef& d, float u, float cam_dist) {
  const float f_in = std::clamp(d.fade_in_to, 0.01f, 0.95f);
  const float f_out = std::clamp(d.fade_out_from, f_in, 0.99f);
  std::array<float, 4> rgba{};
  if (u < f_in) {
    const float k = u / f_in;
    for (int c = 0; c < 4; ++c) rgba[c] = d.rgb_start[c] + (d.rgb_mid[c] - d.rgb_start[c]) * k;
  } else if (u < f_out) {
    rgba = d.rgb_mid;
  } else {
    const float k = (u - f_out) / std::max(1.0f - f_out, 1e-4f);
    for (int c = 0; c < 4; ++c) rgba[c] = d.rgb_mid[c] + (d.rgb_end[c] - d.rgb_mid[c]) * k;
  }
  rgba[3] = std::clamp(rgba[3], 0.0f, 1.0f);
  if (d.near_fade > 0.01f) {
    const float nf = std::clamp((cam_dist - d.near_fade * 0.25f) / std::max(d.near_fade * 0.75f, 0.1f), 0.0f, 1.0f);
    rgba[3] *= nf;
  }
  for (int c = 0; c < 3; ++c) {
    const float vc = std::clamp(rgba[c], 0.0f, 1.0f);
    rgba[c] = vc * vc;
  }
  return rgba;
}

float eval_fm3_car_sphere_fade(const world::ParticleEffectDef& d, const ShiftFrameDesc& frame,
                               const std::array<float, 3>& pos, float cam_dist) {
  // Retail FM3/FM4 CStandardParticleRenderer: fade lit CParticleSystemNew smoke/dust
  // inside each active car bounding sphere [0.65*R, 1.0*R] (R = 2.546 m -> [1.6549, 2.5460] m)
  // across up to 16 cars (FM4 CarPositions[16]/FadeDistances[16]) plus near-camera fade.
  const bool eligible_shader =
      (d.shader_kind == world::ParticleShaderKind::kDefault || d.shader_kind == world::ParticleShaderKind::kSoft ||
       d.shader_kind == world::ParticleShaderKind::kAnimatedSoft ||
       d.shader_kind == world::ParticleShaderKind::kGradientSoft);
  if (d.ext.has_rgb_mid || d.ext.is_fm3_classic || d.ext.is_line_particle || !d.dynamic_lighting || !eligible_shader) {
    return 1.0f;
  }
  constexpr float kOuterR = 2.546f;
  constexpr float kInnerR = 0.65f * kOuterR;  // 1.6549 m
  constexpr float kInvSpan = 1.0f / (kOuterR - kInnerR);
  float fade = std::clamp(cam_dist - 0.5f, 0.0f, 1.0f);
  if (!frame.cars || frame.car_count == 0u) return fade;
  const uint32_t cn = std::min<uint32_t>(frame.car_count, 16u);
  for (uint32_t ci = 0u; ci < cn; ++ci) {
    const double cx = frame.cars[ci].position[0];
    const double cy = frame.cars[ci].position[1];
    const double cz = frame.cars[ci].position[2];
    if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz)) continue;
    const float dx = pos[0] - float(cx);
    const float dy = pos[1] - float(cy);
    const float dz = pos[2] - float(cz);
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist < kOuterR) {
      fade *= std::clamp((dist - kInnerR) * kInvSpan, 0.0f, 1.0f);
    }
  }
  return fade;
}

void build_guest_sprite(const world::ParticleEffectDef& d, const ShiftParticleState& gp,
                        const ShiftParticleEmitterState& em, const ShiftFrameDesc& frame, uint16_t t0, uint16_t t1,
                        const std::array<float, 3>& eye_game, std::vector<KeyedSprite>& alpha_sorted,
                        std::vector<world::ParticleSprite>& out_additive, uint32_t& rejected, uint32_t& expired) {
  if (!finite3(gp.pos) || !std::isfinite(gp.size_x) || !std::isfinite(gp.size_y) || !std::isfinite(gp.age_sec) ||
      !std::isfinite(gp.lifetime_sec) || gp.lifetime_sec <= 1e-4f || gp.age_sec < 0.0f) {
    ++rejected;
    return;
  }
  if (gp.age_sec >= gp.lifetime_sec) {
    ++expired;
    return;
  }
  const bool local = (em.flags & SHIFT_PARTICLE_EMITTER_LOCAL_SPACE) != 0u;
  const std::array<float, 3> pos =
      local ? xform_local_pos(gp.pos, em.world_mat) : std::array<float, 3>{gp.pos[0], gp.pos[1], gp.pos[2]};
  const float raw_vel[3] = {
      std::isfinite(gp.vel[0]) ? gp.vel[0] : 0.0f,
      std::isfinite(gp.vel[1]) ? gp.vel[1] : 0.0f,
      std::isfinite(gp.vel[2]) ? gp.vel[2] : 0.0f,
  };
  const std::array<float, 3> vel =
      local ? xform_local_vec(raw_vel, em.world_mat) : std::array<float, 3>{raw_vel[0], raw_vel[1], raw_vel[2]};

  const float dx = pos[0] - eye_game[0];
  const float dy = pos[1] - eye_game[1];
  const float dz = pos[2] - eye_game[2];
  const float dist2 = dx * dx + dy * dy + dz * dz;
  const float cam_dist = std::sqrt(dist2);
  const float u = std::clamp(gp.age_sec / gp.lifetime_sec, 0.0f, 1.0f);
  auto rgba = eval_retail_rgba(d, u, cam_dist);
  rgba[3] *= eval_fm3_car_sphere_fade(d, frame, pos, cam_dist);
  if (rgba[3] <= 0.004f) return;

  world::ParticleSprite sp{};
  sp.pos = pos;
  sp.vel = vel;
  if (d.ext.is_line_particle) {
    const float vlen = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    const float half_s = std::fabs(gp.size_x);
    sp.size_x = std::clamp(half_s * 0.15f, 0.008f, 0.03f);
    sp.size_y = std::max(std::min(vlen * half_s, d.ext.line_max_length), 0.02f);
  } else {
    // Retail CParticle +32/+34 & SParticleNew +60 store half-extent radius ([-1,+1] VS corners);
    // particle.vert uses [-0.5,+0.5] corners, so full quad diameter = 2.0 * size_x/y.
    sp.size_x = std::max(std::fabs(gp.size_x) * 2.0f, 0.015f);
    sp.size_y = std::max(std::fabs(gp.size_y) * 2.0f, 0.015f);
  }
  sp.spin_rad = std::isfinite(gp.rotation_rad) ? gp.rotation_rad : 0.0f;
  const bool is_soft =
      (d.shader_kind == world::ParticleShaderKind::kSoft || d.shader_kind == world::ParticleShaderKind::kAnimatedSoft ||
       d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnlySoft ||
       d.shader_kind == world::ParticleShaderKind::kGradientSoft);
  sp.soft_depth_m = is_soft ? std::clamp(d.density > 0.01f ? d.density : 1.0f, 0.05f, 3.5f) : 0.0f;
  sp.rgba = rgba;
  sp.age_u = u;
  sp.light_influence = d.light_influence;
  sp.headlight_power = d.headlight_power;
  sp.max_screen_size = std::max(d.max_screen_size, 0.01f);
  sp.frames_x = std::max(1, d.num_frames_x);
  sp.frames_y = std::max(1, d.num_frames_y);
  const int seed_i = std::max(0, int(std::isfinite(gp.rand_seed) ? gp.rand_seed : 0.0f));
  const int anim_row = (sp.frames_y > 1) ? (seed_i % sp.frames_y) : 0;
  const int grad_rows = std::max(1, d.num_gradient_rows);
  const int grad_row = (grad_rows > 1) ? (seed_i % grad_rows) : 0;
  const bool row_only = (d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnly ||
                         d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnlyGradient ||
                         d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnlySoft);
  world::eval_retail_flipbook_frame(u, d.anim_rate, sp.frames_x, sp.frames_y, anim_row, row_only, sp.frame_index,
                                    sp.ext.frame_index_next, sp.ext.frame_blend);
  sp.ext.spec_scale = d.ext.specular_light_influence;
  sp.ext.spec_power = d.ext.spec_light_power;
  sp.ext.min_diffuse = d.ext.spec_light_min_dif;
  sp.ext.force_edge_on_fade_off = d.ext.force_edge_on_fade_off;
  sp.ext.facing_matches_velocity = d.ext.facing_matches_velocity;
  sp.ext.untextured = d.ext.is_line_particle || (d.ext.is_fm3_classic && d.texture_name.empty());
  sp.ext.apply_fog = d.ext.is_fm3_classic;
  sp.ext.has_custom_uv_rect = d.ext.has_custom_uv_rect;
  std::memcpy(sp.ext.custom_uv_rect, d.ext.custom_uv_rect, sizeof(sp.ext.custom_uv_rect));
  sp.texture_slot = sp.ext.untextured ? 0u : t0;
  sp.use_gradient = (d.shader_kind == world::ParticleShaderKind::kGradient ||
                     d.shader_kind == world::ParticleShaderKind::kGradientSoft ||
                     d.shader_kind == world::ParticleShaderKind::kAnimatedGradient ||
                     d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnlyGradient);
  sp.texture2_slot = sp.use_gradient ? t1 : 0u;
  sp.gradient_row_v = (float(grad_row) + 0.5f) / float(grad_rows);
  sp.additive = d.additive;
  sp.velocity_aligned = d.velocity_quad;
  sp.dynamic_lighting = d.dynamic_lighting;
  sp.render_in_mirror = d.render_in_mirror;

  if (sp.additive) {
    out_additive.push_back(sp);
  } else {
    alpha_sorted.push_back({dist2, sp});
  }
}

}  // namespace

void reconcile_guest_particles(const world::ParticleLibrary& lib, const ShiftFrameDesc& frame,
                               const std::array<float, 3>& eye_game, std::vector<world::ParticleSprite>& out_alpha,
                               std::vector<world::ParticleSprite>& out_additive,
                               std::vector<std::string>& out_used_textures, ParticleReconcileDiag* out_diag) {
  out_alpha.clear();
  out_additive.clear();
  out_used_textures.clear();

  ParticleReconcileDiag diag{};
  if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_PARTICLES) == 0u || !frame.particle_emitters ||
      frame.particle_emitter_count == 0u || !frame.particles || frame.particle_count == 0u) {
    if (out_diag) *out_diag = std::move(diag);
    return;
  }

  diag.input_emitter_count = frame.particle_emitter_count;
  diag.input_particle_count = frame.particle_count;

  struct RawSvHash {
    using is_transparent = void;
    size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
    size_t operator()(const std::string& s) const noexcept { return std::hash<std::string_view>{}(s); }
  };
  struct RawSvEq {
    using is_transparent = void;
    bool operator()(std::string_view a, std::string_view b) const noexcept { return a == b; }
  };
  thread_local std::unordered_map<std::string, uint16_t> tex_slots;
  tex_slots.clear();
  thread_local const world::ParticleLibrary* cached_lib = nullptr;
  thread_local uint64_t cached_lib_gen = 0u;
  thread_local size_t cached_effect_count = 0u;
  thread_local std::unordered_map<std::string, const world::ParticleEffectDef*, RawSvHash, RawSvEq> def_cache;
  const uint64_t lib_gen = lib.generation();
  const size_t effect_count = lib.effects().size();
  if (cached_lib != &lib || cached_lib_gen != lib_gen || cached_effect_count != effect_count) {
    cached_lib = &lib;
    cached_lib_gen = lib_gen;
    cached_effect_count = effect_count;
    def_cache.clear();
  }
  thread_local std::vector<KeyedSprite> alpha_sorted;
  alpha_sorted.clear();
  alpha_sorted.reserve(frame.particle_count);

  for (uint32_t ei = 0u; ei < frame.particle_emitter_count; ++ei) {
    const auto& em = frame.particle_emitters[ei];
    if (em.particle_count == 0u || em.first_particle >= frame.particle_count) continue;
    size_t raw_len = 0u;
    while (raw_len < sizeof(em.effect_name) && em.effect_name[raw_len] != '\0') ++raw_len;
    const std::string_view raw_sv(em.effect_name, raw_len);
    const world::ParticleEffectDef* def = nullptr;
    if (const auto dit = def_cache.find(raw_sv); dit != def_cache.end()) {
      def = dit->second;
    } else {
      const std::string key = normalize_effect_key(em.effect_name, sizeof(em.effect_name));
      def = resolve_guest_effect_def(lib, key);
      if (def_cache.size() > 512u) def_cache.clear();
      def_cache.emplace(std::string(raw_sv), def);
    }
    if (!def) {
      ++diag.unresolved_effect_count;
      const std::string key = normalize_effect_key(em.effect_name, sizeof(em.effect_name));
      if (!key.empty() && std::find(diag.unresolved_effects.begin(), diag.unresolved_effects.end(), key) ==
                              diag.unresolved_effects.end()) {
        diag.unresolved_effects.push_back(key);
      }
      continue;
    }
    const uint16_t t0 = intern_tex_slot(def->texture_name, tex_slots, out_used_textures);
    const uint16_t t1 = intern_tex_slot(def->texture2_name, tex_slots, out_used_textures);
    const uint32_t end_p = std::min(frame.particle_count, em.first_particle + em.particle_count);
    for (uint32_t pi = em.first_particle; pi < end_p; ++pi) {
      build_guest_sprite(*def, frame.particles[pi], em, frame, t0, t1, eye_game, alpha_sorted, out_additive,
                         diag.rejected_particle_count, diag.expired_particle_count);
    }
  }

  std::sort(alpha_sorted.begin(), alpha_sorted.end(),
            [](const KeyedSprite& a, const KeyedSprite& b) { return a.dist2 > b.dist2; });
  out_alpha.reserve(alpha_sorted.size());
  for (auto& ks : alpha_sorted) out_alpha.push_back(std::move(ks.sprite));

  diag.emitted_alpha_count = uint32_t(out_alpha.size());
  diag.emitted_add_count = uint32_t(out_additive.size());
  if (out_diag) *out_diag = std::move(diag);
}

void emit_guest_backfire_pulses(const ShiftFrameDesc& frame, std::span<const std::array<float, 3>> player_exhaust_tips,
                                world::ParticleSystem& sys) {
  if (!frame.cars || frame.car_count == 0u) return;
  const ShiftCarState& p0 = frame.cars[0];
  const uint32_t max_cars =
      std::min<uint32_t>(frame.car_count, static_cast<uint32_t>(world::SkidMarkSystem::kMaxSkidVehicles));
  for (uint32_t ci = 0u; ci < max_cars; ++ci) {
    const ShiftCarState& cs = frame.cars[ci];
    if (cs.backfire_pulse == 0u) continue;
    if (ci > 0u) {
      const double dx = cs.position[0] - p0.position[0];
      const double dz = cs.position[2] - p0.position[2];
      if (dx * dx + dz * dz > 120.0 * 120.0) continue;
    }
    const drive::Quat q{cs.orientation_quat[0], cs.orientation_quat[1], cs.orientation_quat[2], cs.orientation_quat[3]};
    const drive::Vec3 cfwd = drive::rotate(q, {0.0, 0.0, 1.0});
    const drive::Vec3 cright = drive::rotate(q, {1.0, 0.0, 0.0});
    const drive::Vec3 cup = drive::rotate(q, {0.0, 1.0, 0.0});
    const std::array<float, 3> exhaust_dir{float(-cfwd.x), float(-cfwd.y) + 0.05f, float(-cfwd.z)};
    const std::array<float, 3> car_vel{cs.velocity[0], cs.velocity[1], cs.velocity[2]};
    if (ci == 0u && !player_exhaust_tips.empty()) {
      const size_t n = std::min<size_t>(player_exhaust_tips.size(), 4u);
      for (size_t ti = 0u; ti < n; ++ti) {
        const drive::Vec3 tw = drive::rotate(q, {double(player_exhaust_tips[ti][0]), double(player_exhaust_tips[ti][1]),
                                                 double(player_exhaust_tips[ti][2])});
        const std::array<float, 3> tip{float(cs.position[0] + tw.x), float(cs.position[1] + tw.y),
                                       float(cs.position[2] + tw.z)};
        sys.spawn_burst("backfire", tip, exhaust_dir, car_vel, 2, 1.4f);
      }
    } else {
      const std::array<float, 3> tip{float(cs.position[0] - cfwd.x * 1.85 + cright.x * 0.40 - cup.x * 0.05),
                                     float(cs.position[1] - cfwd.y * 1.85 + cright.y * 0.40 - cup.y * 0.05),
                                     float(cs.position[2] - cfwd.z * 1.85 + cright.z * 0.40 - cup.z * 0.05)};
      sys.spawn_burst("backfire", tip, exhaust_dir, car_vel, 2, 1.4f);
    }
  }
}

void append_aux_particle_sprites(const std::vector<world::ParticleSprite>& src,
                                 const std::vector<std::string>& src_textures, std::vector<world::ParticleSprite>& dst,
                                 std::vector<std::string>& dst_textures) {
  if (src.empty()) return;
  auto remap = [&](uint16_t slot) -> uint16_t {
    if (slot == 0u || slot > src_textures.size()) return 0u;
    const std::string& name = src_textures[slot - 1u];
    for (size_t i = 0u; i < dst_textures.size(); ++i) {
      if (dst_textures[i] == name) return uint16_t(i + 1u);
    }
    dst_textures.push_back(name);
    return uint16_t(dst_textures.size());
  };
  dst.reserve(dst.size() + src.size());
  for (world::ParticleSprite sp : src) {
    sp.texture_slot = remap(sp.texture_slot);
    sp.texture2_slot = remap(sp.texture2_slot);
    dst.push_back(sp);
  }
}

void reconcile_guest_and_aux_particles(const world::ParticleLibrary& lib, const ShiftFrameDesc& frame,
                                       const std::array<float, 3>& eye_game, world::ParticleSystem& sys,
                                       std::vector<world::ParticleSprite>& out_alpha,
                                       std::vector<world::ParticleSprite>& out_additive,
                                       std::vector<std::string>& out_used_textures, ParticleReconcileDiag* out_diag) {
  reconcile_guest_particles(lib, frame, eye_game, out_alpha, out_additive, out_used_textures, out_diag);
  if (sys.live_count() == 0u) return;
  thread_local std::vector<world::ParticleSprite> aux_alpha;
  thread_local std::vector<world::ParticleSprite> aux_add;
  sys.build_sprites(eye_game, aux_alpha, aux_add);
  append_aux_particle_sprites(aux_alpha, sys.used_textures(), out_alpha, out_used_textures);
  append_aux_particle_sprites(aux_add, sys.used_textures(), out_additive, out_used_textures);
  if (out_diag) {
    out_diag->emitted_alpha_count = uint32_t(out_alpha.size());
    out_diag->emitted_add_count = uint32_t(out_additive.size());
  }
}

}  // namespace shift::forzatech_render
