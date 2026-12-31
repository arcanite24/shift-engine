// Title-agnostic Showroom core helpers: part/LOD classification, texture slot resolution,
// and GPU resource teardown.
#include "render/particle_gpu_pool.h"
#include "render/showroom_skinned_pgeo.h"
#include "render/spectator_gpu_buffer.h"
#include "render/xb1_rain_vfx_pass.h"
#include "render/xb1_sky_pass.h"
#include "render/xb1_ssr_pass.h"
#include "showroom_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "cars/bake.h"
#include "render/pgeo_tex_async.h"
#include "render/showroom_damage_deform.h"
#include "render/showroom_driver_variants.h"
#include "render/weather_state.h"
#include "render/weather_vfx.h"
#include "render/world_cubemap_upload.h"
#include "render/world_draw_grid.h"
#include "shift/core/string_utils.h"

namespace carview {

using shift::core::iends_with_ascii;
using shift::core::istarts_with_ascii;
using shift::core::lower_ascii;

std::string tyre_texture_member(const std::string& sheet, const std::string& tyre_media) {
  const char letter = tyre_media.size() > 4 ? tyre_media[4] : 'a';
  if (iends_with_ascii(sheet, "_nrm")) return sheet.substr(0, sheet.size() - 4) + letter + "_nrm.xds";
  return sheet + letter + "_clr.xds";
}

bool hidden_variant(const std::string& name, const std::set<std::string>& real) {
  const std::string n = lower_ascii(name);
  if (iends_with_ascii(n, "race")) return true;
  if (n.size() > 1) {
    const char last = n.back();
    if (last >= 'b' && last <= 'h') {
      const std::string stem = n.substr(0, n.size() - 1);
      for (char c = 'a'; c < last; ++c) {
        if (real.count(stem + c)) return true;
      }
    }
  }
  return false;
}

std::string family_member(const std::string& name) {
  const std::string n = lower_ascii(name);
  const size_t us = n.find('_');
  const std::string base = (us == std::string::npos) ? n : n.substr(0, us);
  if (base.empty()) return {};
  if (base == "cagerace" || base == "hoodpsrace" || base == "hoodcirace") return base;
  if (istarts_with_ascii(base, "exhaust")) {
    const size_t rem = base.size() - 7;
    if (rem == 1 && base[7] >= 'a' && base[7] <= 'z') return base;
    if (rem == 2 && (base[7] == 'l' || base[7] == 'r') && base[8] >= 'a' && base[8] <= 'z') return base;
  }
  if ((istarts_with_ascii(base, "glass") || istarts_with_ascii(base, "lexan")) && base.back() == 'b') {
    bool ok = true;
    for (size_t i = 5; i + 1 < base.size(); ++i) {
      const char c = base[i];
      if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
        ok = false;
        break;
      }
    }
    if (ok) return base;
  }
  static constexpr std::string_view kPrefixes[] = {
      "bumperframef", "bumperframer", "bumperf",  "bumperr", "skirtl",  "skirtr",   "wingcenter",
      "wingendl",     "wingendr",     "wing",     "spoiler", "hood",    "rollcage", "fenderfl",
      "fenderfr",     "fenderrl",     "fenderrr", "fenderl", "fenderr", "fender",
  };
  for (std::string_view p : kPrefixes) {
    if (base.size() <= p.size() || base.compare(0, p.size(), p) != 0) continue;
    const std::string_view suf(base.data() + p.size(), base.size() - p.size());
    if (p == "fender" && (suf == "l" || suf == "r")) continue;
    if ((suf.size() == 1 && suf[0] >= 'a' && suf[0] <= 'z') || suf == "race") return base;
  }
  return {};
}

bool stock_hidden(const std::string& member, const cars::bake::StockRow& stock) {
  if (istarts_with_ascii(member, "exhaust")) {
    const size_t rem = member.size() - 7;
    if (rem == 1 && member[7] >= 'a' && member[7] <= 'z') return member[7] != 'a';
    if (rem == 2 && (member[7] == 'l' || member[7] == 'r') && member[8] >= 'a' && member[8] <= 'z')
      return member[8] != 'a';
  }
  return !std::binary_search(stock.parts.begin(), stock.parts.end(), member);
}

bool stub_pool(const std::vector<bake::Vertex>& pool) {
  if (pool.size() <= 6) return true;
  if (pool.size() > 24) return false;
  std::array<float, 3> lo = pool[0].position, hi = lo;
  for (const auto& v : pool) {
    for (size_t k = 0; k < 3; ++k) {
      lo[k] = std::min(lo[k], v.position[k]);
      hi[k] = std::max(hi[k], v.position[k]);
    }
  }
  const float x = hi[0] - lo[0], y = hi[1] - lo[1], z = hi[2] - lo[2];
  if (pool.size() == 17 && std::max({x, y, z}) - std::min({x, y, z}) <= 0.02f) return true;
  for (const auto& v : pool) {
    for (size_t k = 0; k < 3; ++k) {
      if (std::fabs(v.position[k] - lo[k]) > 0.001f && std::fabs(v.position[k] - hi[k]) > 0.001f) return false;
    }
  }
  return true;
}

int32_t best_lod(const bake::Part& part, int32_t min_lod) {
  std::set<int32_t> lods;
  for (const auto& s : part.subsections) {
    if ((s.material != MaterialClass::kHidden || cars::is_blur_rim_technique(s.technique)) && !s.indices.empty()) {
      lods.insert(s.lod);
    }
  }
  if (min_lod > 0 && !stub_pool(part.lod_vertices)) {
    for (int32_t lod : lods) {
      if (lod >= min_lod) return lod;
    }
    int32_t highest_ext = -1;
    for (int32_t lod : lods) {
      if (lod >= 1) highest_ext = lod;
    }
    if (highest_ext >= 1) return highest_ext;
  }
  const bool lod0_coarse = lods.count(0) && lods.size() > 1 && part.lod0_vertices.size() * 4 < part.lod_vertices.size();
  for (int32_t lod : lods) {
    if (lod == 0 && lod0_coarse) continue;
    if (!stub_pool(lod == 0 ? part.lod0_vertices : part.lod_vertices)) return lod;
  }
  return -1;
}

int32_t far_lod_for(const bake::Part& part, int32_t near_lod) {
  if (near_lod < 0 || stub_pool(part.lod_vertices)) return -1;
  std::set<int32_t> lods;
  for (const auto& s : part.subsections) {
    if (s.material != MaterialClass::kHidden && !s.indices.empty() && s.lod > near_lod) lods.insert(s.lod);
  }
  const int32_t want_lo = (near_lod == 0) ? 1 : 2;
  const int32_t want_hi = (near_lod == 0) ? 2 : 3;
  for (int32_t lod : lods) {
    if (lod >= want_lo && lod <= want_hi) return lod;
  }
  return lods.empty() ? -1 : *lods.begin();
}

bool placeholder(const bake::Part& part) {
  return best_lod(part) < 0;
}

void Showroom::destroy_sky_and_vfx_resources(VkDevice d) {
  if (stars_pipe_layout_) vkDestroyPipelineLayout(d, stars_pipe_layout_, nullptr);
  if (sky_set_layout_) vkDestroyDescriptorSetLayout(d, sky_set_layout_, nullptr);
  if (sky_pool_) vkDestroyDescriptorPool(d, sky_pool_, nullptr);
  destroy_ubo_ring(sky_ubo_);
  r_.destroy_buffer(star_vertices_);
  r_.destroy_image(sky_sun_);
  for (auto& m : sky_moons_) r_.destroy_image(m);
  r_.destroy_image(sky_dither_);
  r_.destroy_image(sky_far_f_);
  r_.destroy_image(sky_far_b_);
  r_.destroy_image(sky_far_mask_);
  r_.destroy_image(sky_close_ad_f_);
  r_.destroy_image(sky_close_ad_b_);
  r_.destroy_image(sky_close_am_f_);
  r_.destroy_image(sky_close_am_b_);
  r_.destroy_image(sky_close_tb_f_);
  r_.destroy_image(sky_close_tb_b_);
  if (glow_pipe_) vkDestroyPipeline(d, glow_pipe_, nullptr);
  if (glow_pipe_layout_) vkDestroyPipelineLayout(d, glow_pipe_layout_, nullptr);
  if (glow_set_layout_) vkDestroyDescriptorSetLayout(d, glow_set_layout_, nullptr);
  if (glow_pool_) vkDestroyDescriptorPool(d, glow_pool_, nullptr);
  destroy_dyn_buffer(glow_buf_);
  for (auto& g : glow_tex_) r_.destroy_image(g);
  r_.destroy_image(headlight_cookie_);
  destroy_ubo_ring(headlights_ubo_);
  destroy_dyn_buffer(car_inst_buf_);
  destroy_world_materials_gpu();
  r_.destroy_buffer(empty_inst_ssbo_);
  destroy_dyn_buffer(particle_buf_);
  destroy_dyn_buffer(skid_asphalt_buf_);
  destroy_dyn_buffer(skid_rut_buf_);
  destroy_dyn_buffer(debris_buf_);
  showroom_skinned_pgeo::shutdown(this, r_.allocator_);
  for (auto& [_, pm] : pgeo_gpu_meshes_) {
    r_.destroy_buffer(pm.vb);
    r_.destroy_buffer(pm.ib);
  }
  pgeo_gpu_meshes_.clear();
  for (auto& [_, pt] : pgeo_textures_) r_.destroy_image(pt);
  pgeo_textures_.clear();
  pgeo_tex_sets_.clear();
  pgeo_active_draws_.clear();
  spectator_gpu_buffer::shutdown(this, r_.allocator_);
  destroy_dyn_buffer(spectator_buf_);
  r_.destroy_image(spectator_atlas_);
  r_.destroy_image(spectator_sprites_tex_);
  spectator_set_ = VK_NULL_HANDLE;
  spectator_sprites_set_ = VK_NULL_HANDLE;
  destroy_dyn_buffer(showcase_buf_);
  destroy_dyn_buffer(driver_buf_);
  r_.destroy_image(showcase_tex_);
  if (particle_gpu_pool_) {
    particle_gpu_pool_->destroy(d, r_.allocator_);
    particle_gpu_pool_.reset();
  }
  r_.destroy_image(skid_asphalt_tex_);
  r_.destroy_image(skid_rut_tex_);
  if (particle_alpha_pipe_) vkDestroyPipeline(d, particle_alpha_pipe_, nullptr);
  if (particle_add_pipe_) vkDestroyPipeline(d, particle_add_pipe_, nullptr);
  if (particle_pipe_layout_) vkDestroyPipelineLayout(d, particle_pipe_layout_, nullptr);
  if (particle_set_layout_) vkDestroyDescriptorSetLayout(d, particle_set_layout_, nullptr);
  if (particle_sampler_) vkDestroySampler(d, particle_sampler_, nullptr);
  if (particle_depth_sampler_) vkDestroySampler(d, particle_depth_sampler_, nullptr);
  if (skid_pipe_) vkDestroyPipeline(d, skid_pipe_, nullptr);
  if (skid_pipe_layout_) vkDestroyPipelineLayout(d, skid_pipe_layout_, nullptr);
  if (skid_set_layout_) vkDestroyDescriptorSetLayout(d, skid_set_layout_, nullptr);
  if (skid_pool_) vkDestroyDescriptorPool(d, skid_pool_, nullptr);
  if (skid_sampler_) vkDestroySampler(d, skid_sampler_, nullptr);
}

Showroom::Showroom(Renderer& renderer) : r_(renderer) {
  detail::set_xb1_weather_owner(&r_, this);
}

namespace {
void clear_showroom_side_tables(const void* showroom, const Renderer* r) {
  detail::set_cockpit_camera_active(r, false);
  detail::set_xb1_weather_owner(r, nullptr);
  modern::reset_nextgen_weather_for(showroom);
  modern::reset_weather_vfx_for(showroom);
  world_draw_grid::erase(showroom);
}
void destroy_xb1_showroom_passes(const void* showroom, const Renderer* r) {
  detail::destroy_xb1_sky(showroom);
  detail::destroy_xb1_sky(r);
  detail::destroy_xb1_ssr(r);
  detail::destroy_xb1_rain(r);
}
}  // namespace

Showroom::~Showroom() {
  clear_showroom_side_tables(this, &r_);
  pgeo_tex_async::clear_owner(this);
  clear_smash_hide_state();
  clear_world_cutout_cache();
  VkDevice d = r_.device_;
  if (!d) return;
  if (!skip_wait_idle_on_destroy_) r_.wait_idle();
  destroy_xb1_showroom_passes(this, &r_);
  rt_pipeline_.reset();
  rt_scene_.reset();
  drop_pending_world();
  drop_fading_world(true);
  stop_reaper();
  gpu_world_.reset();
  if (!guest_) r_.set_scene({});
  for (auto& t : gpu_textures_) r_.destroy_image(t);
  for (auto* img : {&custom_livery_img_, &environment_, &shared_dirt_pattern_, &shared_dirt_mask_, &car_dirt_mask_,
                    &shared_glass_crack_, &driver_tex_})
    r_.destroy_image(*img);
  destroy_driver_race_variant(this);
  clear_showroom_damage_morphs(this);
  for (auto& dt : driver_traffic_tex_) r_.destroy_image(dt);
  r_.destroy_buffer(vertex_buffer_);
  r_.destroy_buffer(index_buffer_);
  destroy_ubo_ring(frame_buffer_);
  destroy_ubo_ring(shadow_frame_buffer_);
  destroy_ubo_ring(shadow_frame_mid_buffer_);
  destroy_ubo_ring(shadow_frame_far_buffer_);
  destroy_ubo_ring(env_frame_buffer_);
  destroy_ubo_ring(env_sky_ubo_);
  for (VkPipeline p : {env_world_opaque_, env_world_coverage_, env_car_opaque_, env_sky_pipe_base_,
                       env_sky_pipe_layers_, env_prefilter_pipe_}) {
    if (p) vkDestroyPipeline(d, p, nullptr);
  }
  if (env_prefilter_pipe_layout_) vkDestroyPipelineLayout(d, env_prefilter_pipe_layout_, nullptr);
  if (env_prefilter_set_layout_) vkDestroyDescriptorSetLayout(d, env_prefilter_set_layout_, nullptr);
  if (env_pool_) vkDestroyDescriptorPool(d, env_pool_, nullptr);
  if (dyn_env_mip0_cube_) vkDestroyImageView(d, dyn_env_mip0_cube_, nullptr);
  for (uint32_t m = 0; m < kDynEnvMips; ++m) {
    for (int i = 0; i < 6; ++i) {
      if (dyn_env_mip_faces_[m][i]) vkDestroyImageView(d, dyn_env_mip_faces_[m][i], nullptr);
    }
  }
  for (int i = 0; i < 6; ++i) {
    if (dyn_env_faces_[i]) vkDestroyImageView(d, dyn_env_faces_[i], nullptr);
  }
  r_.destroy_image(dyn_env_);
  r_.destroy_image(dyn_env_depth_);
  r_.destroy_image(mirror_tex_);
  r_.destroy_image(mirror_depth_);
  r_.destroy_buffer(world_vertices_);
  r_.destroy_buffer(world_indices_);
  destroy_dyn_buffer(overlay_buf_);
  cleanup_offscreen_extra_pipelines();
  for (auto& [record, t] : world_textures_) r_.destroy_image(t);
  {
    std::lock_guard<std::mutex> qlock(deferred_uploads_mutex_);
    for (auto& item : deferred_world_textures_) {
      if (item.precreated.image) r_.destroy_image(item.precreated);
    }
    deferred_world_textures_.clear();
    queued_deferred_records_.clear();
  }
  for (VkDescriptorPool p : world_pools_) vkDestroyDescriptorPool(d, p, nullptr);
  if (sampler_) vkDestroySampler(d, sampler_, nullptr);
  if (world_clamp_sampler_) vkDestroySampler(d, world_clamp_sampler_, nullptr);
  if (material_pool_) vkDestroyDescriptorPool(d, material_pool_, nullptr);
  if (pool_) vkDestroyDescriptorPool(d, pool_, nullptr);
  for (VkPipeline p : {opaque_,
                       opaque_after_z_,
                       opaque_drive_,
                       opaque_drive_day_,
                       opaque_drive_clean_,
                       opaque_drive_night_clean_,
                       opaque_drive_after_z_,
                       opaque_cockpit_[0],
                       opaque_cockpit_[1],
                       opaque_inst_,
                       opaque_inst_day_,
                       opaque_inst_after_z_,
                       opaque_cutout_,
                       opaque_cutout_after_z_,
                       opaque_fade_,
                       car_z_prepass_,
                       glass_,
                       glass_mul_,
                       glass_add_,
                       mask_,
                       contact_shadow_pipe_,
                       world_opaque_,
                       world_opaque_day_,
                       world_opaque_after_z_,
                       world_opaque_dither_,
                       world_opaque_dither_day_,
                       world_z_prepass_,
                       world_coverage_,
                       world_coverage_day_,
                       world_billboard_,
                       world_alpha_,
                       world_alpha_day_,
                       world_water_,
                       shadow_world_,
                       shadow_cutout_,
                       shadow_car_,
                       sky_pipe_base_,
                       sky_pipe_layers_,
                       stars_pipe_}) {
    if (p) vkDestroyPipeline(d, p, nullptr);
  }
  if (contact_shadow_pipe_layout_) vkDestroyPipelineLayout(d, contact_shadow_pipe_layout_, nullptr);
  if (sky_pipe_layout_) vkDestroyPipelineLayout(d, sky_pipe_layout_, nullptr);
  destroy_sky_and_vfx_resources(d);
  r_.destroy_image(flat_normal_tex_);
  if (world_pipeline_layout_) vkDestroyPipelineLayout(d, world_pipeline_layout_, nullptr);
  if (pipeline_layout_) vkDestroyPipelineLayout(d, pipeline_layout_, nullptr);
  if (frame_layout_) vkDestroyDescriptorSetLayout(d, frame_layout_, nullptr);
  if (world_material_layout_) vkDestroyDescriptorSetLayout(d, world_material_layout_, nullptr);
  if (material_layout_) vkDestroyDescriptorSetLayout(d, material_layout_, nullptr);
}

uint32_t Showroom::texture_index(const std::string& slot, const bake::Bake& pack, bool lod0, bool optional) {
  if (slot.empty()) return UINT32_MAX;
  const bake::Bake* source = nullptr;
  std::string member, key;
  bool allow_shared_fallback = false;
  if (slot == "@atlas") {
    const auto& colours = car_.car.colours;
    if (colours.empty()) return UINT32_MAX;
    const auto& colour = colours[std::min(options_.colour, colours.size() - 1)];
    member = lod0 && !colour.atlas_lod0.empty() ? colour.atlas_lod0 : colour.atlas_lod;
    if (member.empty()) member = colour.atlas_lod0;
    source = &car_;
    key = "car:" + member;
  } else if (istarts_with_ascii(slot, "car:")) {
    member = slot.substr(4);
    source = &car_;
    key = slot;
    allow_shared_fallback = !optional;
  } else if (istarts_with_ascii(slot, "wheel:")) {
    member = slot.substr(6);
    source = &pack;
    key = (&pack == &wheel_ ? "wheel:" : "tyre-model:") + member;
  } else if (istarts_with_ascii(slot, "tyre:")) {
    member = tyre_texture_member(slot.substr(5), car_.car.tyre_texture_media);
    source = &tyre_textures_;
    key = "tyre:" + member;
  } else if (istarts_with_ascii(slot, "shared:")) {
    member = slot.substr(7);
    source = &shared_;
    key = slot;
  } else if (slot == "livery_mask") {
    member = slot;
    source = &car_;
    key = "car:livery_mask";
  }
  if (!source) return UINT32_MAX;
  if (auto it = texture_by_key_.find(key); it != texture_by_key_.end()) {
    if (it->second != UINT32_MAX || optional) return it->second;
  }
  auto find_in = [](const bake::Bake& b, const std::string& name) -> const bake::Texture* {
    const std::string low = lower_ascii(name);
    for (const auto& t : b.textures) {
      if (t.name == name || lower_ascii(t.name) == low) return &t;
    }
    return nullptr;
  };
  const bake::Texture* found = find_in(*source, member);
  if (!found && allow_shared_fallback && source != &shared_) {
    const std::string shared_key = "shared:" + lower_ascii(member);
    if (auto it = texture_by_key_.find(shared_key); it != texture_by_key_.end() && it->second != UINT32_MAX) {
      texture_by_key_[key] = it->second;
      return it->second;
    }
    found = find_in(shared_, member);
    if (found) {
      const uint32_t index = uint32_t(textures_.size());
      textures_.push_back({found, shared_key});
      texture_by_key_[shared_key] = index;
      texture_by_key_[key] = index;
      return index;
    }
  }
  if (!found) {
    if (!optional) {
      if (texture_by_key_.find(key) == texture_by_key_.end()) notes_.push_back("missing texture " + key);
      texture_by_key_[key] = UINT32_MAX;
    }
    return UINT32_MAX;
  }
  const uint32_t index = uint32_t(textures_.size());
  textures_.push_back({found, key});
  texture_by_key_[key] = index;
  return index;
}

}  // namespace carview
