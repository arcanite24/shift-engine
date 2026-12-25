#include "forzatech_particle_reconcile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>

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

void build_guest_sprite(const world::ParticleEffectDef& d, const ShiftParticleState& gp,
                        const ShiftParticleEmitterState& em, uint16_t t0, uint16_t t1,
                        const std::array<float, 3>& eye_game, std::vector<KeyedSprite>& alpha_sorted,
                        std::vector<world::ParticleSprite>& out_additive, uint32_t& rejected) {
  if (!finite3(gp.pos) || !std::isfinite(gp.size_x) || !std::isfinite(gp.size_y) || !std::isfinite(gp.age_sec) ||
      !std::isfinite(gp.lifetime_sec) || gp.lifetime_sec <= 1e-4f || gp.age_sec < 0.0f ||
      gp.age_sec >= gp.lifetime_sec) {
    ++rejected;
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
  const float u = std::clamp(gp.age_sec / gp.lifetime_sec, 0.0f, 1.0f);
  const auto rgba = eval_retail_rgba(d, u, std::sqrt(dist2));
  if (rgba[3] <= 0.004f) return;

  world::ParticleSprite sp{};
  sp.pos = pos;
  sp.vel = vel;
  sp.size_x = std::max(std::fabs(gp.size_x), 0.015f);
  sp.size_y = std::max(std::fabs(gp.size_y), 0.015f);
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
  sp.max_screen_size = std::clamp(d.max_screen_size, 0.06f, 0.85f);
  sp.frames_x = std::max(1, d.num_frames_x);
  sp.frames_y = std::max(1, d.num_frames_y);
  const int seed_i = std::max(0, int(std::isfinite(gp.rand_seed) ? gp.rand_seed : 0.0f));
  const int anim_row = (sp.frames_y > 1) ? (seed_i % sp.frames_y) : 0;
  const int grad_rows = std::max(1, d.num_gradient_rows);
  const int grad_row = (grad_rows > 1) ? (seed_i % grad_rows) : 0;
  if (d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnly ||
      d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnlyGradient ||
      d.shader_kind == world::ParticleShaderKind::kAnimatedRowOnlySoft) {
    const int col = int(u * float(sp.frames_x) * std::max(d.anim_rate, 0.5f)) % sp.frames_x;
    sp.frame_index = anim_row * sp.frames_x + col;
  } else {
    const int total = sp.frames_x * sp.frames_y;
    sp.frame_index = (total > 1) ? (int(u * float(total) * std::max(d.anim_rate, 0.5f)) % total) : 0;
  }
  sp.texture_slot = t0;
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
  thread_local std::unordered_map<std::string, const world::ParticleEffectDef*, RawSvHash, RawSvEq> def_cache;
  if (cached_lib != &lib) {
    cached_lib = &lib;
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
      def = key.empty() ? nullptr : lib.find_effect(key);
      if (!def && key.rfind("amb_ground_flare_", 0u) == 0u) {
        def = lib.find_effect("amb_ground_flare");
      }
      if (def_cache.size() > 512u) def_cache.clear();
      def_cache.emplace(std::string(raw_sv), def);
    }
    if (!def) {
      ++diag.unresolved_effect_count;
      const std::string key = normalize_effect_key(em.effect_name, sizeof(em.effect_name));
      if (!key.empty()) diag.unresolved_effects.push_back(key);
      continue;
    }
    const uint16_t t0 = intern_tex_slot(def->texture_name, tex_slots, out_used_textures);
    const uint16_t t1 = intern_tex_slot(def->texture2_name, tex_slots, out_used_textures);
    const uint32_t end_p = std::min(frame.particle_count, em.first_particle + em.particle_count);
    for (uint32_t pi = em.first_particle; pi < end_p; ++pi) {
      build_guest_sprite(*def, frame.particles[pi], em, t0, t1, eye_game, alpha_sorted, out_additive,
                         diag.rejected_particle_count);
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

}  // namespace shift::forzatech_render
