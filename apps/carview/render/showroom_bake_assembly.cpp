// Title-agnostic Showroom car-bake draw-list assembly (body, cockpit, stand-ins),
// in-memory bake loading, and Autovista / Forzavista articulated panel animation.
#include "showroom_internal.h"

#include "cars/bake.h"
#include "cars/visual_setup.h"
#include "render/showroom_cockpit_vis.h"
#include "render/showroom_damage_deform.h"
#include "render/showroom_driver_variants.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "titles/shared/vfs_carbin_bake.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace carview {
namespace {

using shift::core::iends_with_ascii;
using shift::core::istarts_with_ascii;
using shift::core::lower_ascii;

std::mutex vfs_paint_mutex;
std::map<const SceneHost*, std::map<size_t, std::shared_ptr<const VfsCarPaint>>> vfs_paint_assets;

uint32_t pack_vfs_paint_rgb(const std::array<float, 3>& rgb) {
  const auto channel = [](float value) {
    return std::isfinite(value) ? uint32_t(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)) : 0u;
  };
  return (channel(rgb[0]) << 16u) | (channel(rgb[1]) << 8u) | channel(rgb[2]);
}

const std::vector<bake::Vertex>* best_vertex_pool(const bake::Part& p) {
  const int32_t b = best_lod(p);
  if (b < 0) return nullptr;
  return b == 0 ? &p.lod0_vertices : &p.lod_vertices;
}

const bake::Part* find_cockpit_part(const bake::Model& cockpit, const std::string& lname) {
  for (const auto& p : cockpit.parts) {
    if (lower_ascii(p.name) == lname && !placeholder(p)) return &p;
  }
  return nullptr;
}

std::array<float, 3> vec3_sub(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

float vec3_dot(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

std::array<float, 3> vec3_cross(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

std::array<float, 3> vec3_norm(const std::array<float, 3>& a) {
  const float len = std::sqrt(vec3_dot(a, a));
  if (len <= 1e-6f) return {0.0f, 0.0f, -1.0f};
  return {a[0] / len, a[1] / len, a[2] / len};
}

bool is_part_hidden(const std::string& name, const std::set<std::string>& real, const ShowroomOptions& options,
                    const cars::bake::StockRow* stock, const std::string& desired_exhaust_letter) {
  if (options.all_variants) return false;
  const std::string n = lower_ascii(name);
  const cars::VisualSetup& vis = options.visual;
  if (vis.show_roll_cage && (family_member(n) == "cagerace" || family_member(n) == "rollcagerace")) return false;
  if (vis.active) {
    const std::string member = family_member(n);
    if (!member.empty()) {
      static const std::regex kExhaust("(exhaust[lr]?)([a-z])");
      std::smatch m;
      if (std::regex_match(member, m, kExhaust)) {
        if (vis.has_exhaust_override) {
          return !std::binary_search(vis.shown_parts.begin(), vis.shown_parts.end(), member);
        }
        const std::string stem = m[1].str();
        const std::string target = (desired_exhaust_letter != "a" && real.count(stem + desired_exhaust_letter))
                                       ? desired_exhaust_letter
                                       : std::string("a");
        return m[2].str() != target;
      }
      return !std::binary_search(vis.shown_parts.begin(), vis.shown_parts.end(), member);
    }
    if (std::binary_search(vis.removed_parts.begin(), vis.removed_parts.end(), n)) return true;
    return hidden_variant(n, real);
  }
  if (stock) {
    const std::string member = family_member(n);
    if (!member.empty()) return stock_hidden(member, *stock);
    if (std::binary_search(stock->removed.begin(), stock->removed.end(), n)) return true;
  }
  return hidden_variant(n, real);
}

void build_hinge_rotation_matrix(const std::array<float, 3>& pivot, const std::array<float, 3>& axis_in,
                                 float angle_rad, float out_m[16]) {
  const auto ax = vec3_norm(axis_in);
  const float c = std::cos(angle_rad);
  const float s = std::sin(angle_rad);
  const float omc = 1.0f - c;
  const float x = ax[0], y = ax[1], z = ax[2];
  float r[16];
  identity(r);
  r[0] = c + x * x * omc;
  r[1] = y * x * omc + z * s;
  r[2] = z * x * omc - y * s;
  r[4] = x * y * omc - z * s;
  r[5] = c + y * y * omc;
  r[6] = z * y * omc + x * s;
  r[8] = x * z * omc + y * s;
  r[9] = y * z * omc - x * s;
  r[10] = c + z * z * omc;

  float t_neg[16], t_pos[16], tmp[16];
  identity(t_neg);
  t_neg[12] = -pivot[0];
  t_neg[13] = -pivot[1];
  t_neg[14] = -pivot[2];
  identity(t_pos);
  t_pos[12] = pivot[0];
  t_pos[13] = pivot[1];
  t_pos[14] = pivot[2];
  multiply(r, t_neg, tmp);
  multiply(t_pos, tmp, out_m);
}

void extract_steering_wheel_rig(const bake::Part& sw, std::array<float, 3>& out_pivot, std::array<float, 3>& out_axis,
                                float& out_radius, bool& out_valid, bool& out_butterfly) {
  if (const auto* pool = best_vertex_pool(sw)) {
    compute_steering_wheel_pivot_and_axis(*pool, out_pivot, out_axis, out_radius, out_valid, &out_butterfly);
  }
}

void extract_gauge_needle_rig(const bake::Part& pmin, const bake::Part* pmid, const bake::Part& pmax,
                              std::array<float, 3>& out_pivot, std::array<float, 3>& out_axis, float& out_ang_mid,
                              float& out_ang_max, bool& out_valid) {
  const auto* v0 = best_vertex_pool(pmin);
  const auto* v1 = pmid ? best_vertex_pool(*pmid) : nullptr;
  const auto* v2 = best_vertex_pool(pmax);
  if (!v0 || !v2 || v0->empty() || v0->size() != v2->size()) return;
  size_t i_piv = 0, i_tip = 0;
  float d_min = 1e30f, d_max = -1.0f;
  for (size_t i = 0; i < v0->size(); ++i) {
    const auto diff = vec3_sub((*v2)[i].position, (*v0)[i].position);
    const float d2 = vec3_dot(diff, diff);
    if (d2 < d_min) {
      d_min = d2;
      i_piv = i;
    }
    if (d2 > d_max) {
      d_max = d2;
      i_tip = i;
    }
  }
  if (d_max <= 1e-6f) return;
  const auto piv = (*v0)[i_piv].position;
  const auto u0 = vec3_norm(vec3_sub((*v0)[i_tip].position, piv));
  const auto u2 = vec3_norm(vec3_sub((*v2)[i_tip].position, piv));
  if (v1 && v1->size() == v0->size()) {
    const auto u1 = vec3_norm(vec3_sub((*v1)[i_tip].position, piv));
    auto ax = vec3_cross(u0, u1);
    if (vec3_dot(ax, ax) < 1e-6f) ax = vec3_cross(u0, u2);
    if (vec3_dot(ax, ax) <= 1e-6f) return;
    ax = vec3_norm(ax);
    float a1 = std::atan2(vec3_dot(vec3_cross(u0, u1), ax), vec3_dot(u0, u1));
    if (a1 < 0.0f) a1 += 6.2831853f;
    float a2 = std::atan2(vec3_dot(vec3_cross(u1, u2), ax), vec3_dot(u1, u2));
    if (a2 < 0.0f) a2 += 6.2831853f;
    out_valid = true;
    out_pivot = piv;
    out_axis = ax;
    out_ang_mid = a1;
    out_ang_max = a1 + a2;
    return;
  }
  auto ax = vec3_cross(u0, u2);
  if (vec3_dot(ax, ax) <= 1e-6f) return;
  ax = vec3_norm(ax);
  float am = std::atan2(vec3_dot(vec3_cross(u0, u2), ax), vec3_dot(u0, u2));
  if (am < 0.0f) am += 6.2831853f;
  out_valid = true;
  out_pivot = piv;
  out_axis = ax;
  out_ang_mid = am * 0.5f;
  out_ang_max = am;
}

std::string variant_stem_of(const std::string& n) {
  return n.size() > 1 && n.back() >= 'a' && n.back() <= 'h' ? n.substr(0, n.size() - 1) : std::string();
}

std::vector<std::string> collect_stand_in_parts(const bake::Model& body, const bake::Model* cockpit,
                                                const bake::Model& exterior, const std::set<std::string>& body_names,
                                                const std::set<std::string>& body_real,
                                                const std::set<std::string>& cockpit_real,
                                                const std::set<std::string>& skip_names, const ShowroomOptions& options,
                                                const cars::bake::StockRow* stock, const std::string& desired_exhaust) {
  std::set<std::string> stand_ins;
  for (const auto& p : body.parts) {
    if (placeholder(p)) stand_ins.insert(lower_ascii(p.name));
  }
  if (cockpit) {
    for (const auto& p : cockpit->parts) {
      if (placeholder(p) && !body_names.count(lower_ascii(p.name))) stand_ins.insert(lower_ascii(p.name));
    }
  }
  std::set<std::string> real = body_real;
  real.insert(cockpit_real.begin(), cockpit_real.end());
  std::set<std::string> stems_drawn;
  for (const auto& n : real) {
    const std::string s = variant_stem_of(n);
    if (!s.empty()) stems_drawn.insert(s);
  }
  std::vector<std::string> fill;
  for (const auto& n : stand_ins) {
    if (n == "wheel" || skip_names.count(n) || iends_with_ascii(n, "_mid") || iends_with_ascii(n, "_max")) continue;
    const bool has_vis = stock || options.visual.active || options.visual.show_roll_cage;
    const bool by_stock = has_vis && !family_member(n).empty();
    if (has_vis && is_part_hidden(n, real, options, stock, desired_exhaust)) continue;
    if (!by_stock && iends_with_ascii(n, "race")) continue;
    const std::string stem = by_stock ? std::string() : variant_stem_of(n);
    if (!options.all_variants && !stem.empty() && stems_drawn.count(stem)) continue;
    for (const auto& e : exterior.parts) {
      if (lower_ascii(e.name) == n && !placeholder(e)) {
        fill.push_back(e.name);
        if (!stem.empty()) stems_drawn.insert(stem);
      }
    }
  }
  return fill;
}

void apply_panel_transform_to_draw(int8_t anim_part, const std::array<float, 3>& pmin, const std::array<float, 3>& pmax,
                                   const std::array<float, 3>& centre, const float rest_model[16],
                                   const std::array<float, 4>& open, float out_model[16]) {
  float t = 0.0f;
  std::array<float, 3> pivot = centre;
  std::array<float, 3> axis{1.0f, 0.0f, 0.0f};
  float angle = 0.0f;
  if (anim_part == 11) {
    t = open[0];
    pivot = {0.5f * (pmin[0] + pmax[0]), pmax[1], pmax[2]};
    angle = 0.68f * t;
  } else if (anim_part == 13) {
    t = open[1];
    pivot = {pmin[0], 0.5f * (pmin[1] + pmax[1]), pmin[2]};
    axis = {0.0f, 1.0f, 0.0f};
    angle = -1.05f * t;
  } else if (anim_part == 14) {
    t = open[2];
    pivot = {pmax[0], 0.5f * (pmin[1] + pmax[1]), pmin[2]};
    axis = {0.0f, 1.0f, 0.0f};
    angle = 1.05f * t;
  } else {
    t = open[3];
    pivot = {0.5f * (pmin[0] + pmax[0]), pmax[1], pmin[2]};
    angle = -0.82f * t;
  }
  if (t <= 1e-4f) {
    std::memcpy(out_model, rest_model, 16 * sizeof(float));
    return;
  }
  float rot[16];
  build_hinge_rotation_matrix(pivot, axis, angle, rot);
  multiply(rot, rest_model, out_model);
}

void select_car_models(const std::vector<bake::Model>& models, const bake::Model*& body, const bake::Model*& exterior,
                       const bake::Model*& cockpit, bool& exterior_real) {
  size_t best_lod0 = 0;
  size_t best_ext = 0;
  size_t best_cockpit = 0;
  for (const auto& m : models) {
    size_t real_parts = 0;
    for (const auto& p : m.parts) {
      if (!placeholder(p)) ++real_parts;
    }
    if (m.role == Role::kLod0 && real_parts > best_lod0) {
      body = &m;
      best_lod0 = real_parts;
    }
    if (m.role == Role::kExterior && (exterior == nullptr || real_parts > best_ext)) {
      exterior = &m;
      exterior_real = real_parts > 0;
      best_ext = real_parts;
    }
    if (m.role == Role::kCockpit && real_parts > best_cockpit) {
      cockpit = &m;
      best_cockpit = real_parts;
    }
  }
}

}  // namespace

thread_local const VfsCarPaintScope* VfsCarPaintScope::active_ = nullptr;

void store_vfs_car_paint(const SceneHost* host, size_t asset, VfsCarPaint paint) {
  const std::lock_guard lock(vfs_paint_mutex);
  vfs_paint_assets[host][asset] = std::make_shared<const VfsCarPaint>(std::move(paint));
}

void clear_vfs_car_paint(const SceneHost* host) {
  const std::lock_guard lock(vfs_paint_mutex);
  vfs_paint_assets.erase(host);
}

VfsCarPaintScope::VfsCarPaintScope(const ShowroomOptions& options, const SceneHost* host, size_t asset)
    : previous_(active_), options_(options) {
  const std::lock_guard lock(vfs_paint_mutex);
  if (const auto entry = vfs_paint_assets.find(host); entry != vfs_paint_assets.end()) {
    if (const auto settings = entry->second.find(asset); settings != entry->second.end()) paint_ = settings->second;
  }
  active_ = this;
}

VfsCarPaintScope::VfsCarPaintScope(const ShowroomOptions& options, std::shared_ptr<const VfsCarPaint> paint)
    : previous_(active_), options_(options), paint_(std::move(paint)) {
  active_ = this;
}

VfsCarPaintScope::~VfsCarPaintScope() {
  active_ = previous_;
}

const VfsCarPaint* VfsCarPaintScope::get(const ShowroomOptions& options) {
  return active_ && &active_->options_ == &options ? active_->paint_.get() : nullptr;
}

void append_vfs_oem_colours(std::span<const shift::catalog::CatalogPaintSwatch> swatches,
                            const cars::bake::Colour& atlas, std::vector<cars::bake::Colour>& colours,
                            const std::set<std::string>* available_textures) {
  for (const auto& swatch : swatches) {
    auto colour = atlas;
    colour.id = colour.sequence = swatch.sequence;
    colour.metallic = swatch.metallic;
    colour.rgb = pack_vfs_paint_rgb(swatch.rgb);
    colour.has_stripe = swatch.has_stripe;
    colour.stripe_rgb = swatch.has_stripe ? pack_vfs_paint_rgb(swatch.stripe_rgb) : 0u;
    if (available_textures && !swatch.base_texture.empty()) {
      std::string stem = shift::core::lower_ascii(swatch.base_texture);
      if (const size_t slash = stem.find_last_of("/\\"); slash != std::string::npos) stem = stem.substr(slash + 1);
      if (const size_t dot = stem.rfind('.'); dot != std::string::npos) stem.resize(dot);
      if (!stem.empty()) {
        const std::string l0 = stem + "_lod0.xds", l1 = stem + ".xds";
        const bool has0 = available_textures->count(l0) != 0, has1 = available_textures->count(l1) != 0;
        if (has0 || has1) {
          colour.atlas_lod0 = has0 ? l0 : l1;
          colour.atlas_lod = has1 ? l1 : l0;
        }
      }
    }
    colours.push_back(std::move(colour));
  }
}

void add_vfs_color_override(VfsCarPaint& paint, std::span<const cars::bake::Colour> colours, int sequence,
                            std::string_view xml) {
  auto swatch = std::find_if(colours.begin(), colours.end(),
                             [sequence](const auto& colour) { return colour.sequence == sequence; });
  if (swatch == colours.end() && sequence > 0 && size_t(sequence) <= colours.size())
    swatch = colours.begin() + (sequence - 1);
  auto params = swatch != colours.end() && swatch->metallic ? paint.settings.metallic : paint.settings.normal;
  if (cars::parse_shader_settings_xml(xml, params)) {
    paint.overrides.color_overrides[sequence] = params;
    paint.overrides.loaded_any = true;
  }
}

size_t vfs_oem_colour_index(const cars::bake::CarInfo& car, const std::array<float, 3>& rgb, int8_t prefer_stripe,
                            const std::array<float, 3>* stripe_rgb, uint8_t oem_color_seq) {
  const uint32_t packed = pack_vfs_paint_rgb(rgb);
  const auto near_rgb = [](uint32_t a, uint32_t b, int tol) {
    return std::abs(int((a >> 16u) & 0xffu) - int((b >> 16u) & 0xffu)) <= tol &&
           std::abs(int((a >> 8u) & 0xffu) - int((b >> 8u) & 0xffu)) <= tol &&
           std::abs(int(a & 0xffu) - int(b & 0xffu)) <= tol;
  };
  if (oem_color_seq != 0u && prefer_stripe < 0) {
    for (size_t i = 0; i < car.colours.size(); ++i)
      if (car.colours[i].sequence == int(oem_color_seq) && near_rgb(car.colours[i].rgb, packed, 2)) return i;
  }
  if (prefer_stripe >= 0) {
    const bool want = prefer_stripe > 0;
    for (int tol : {0, 2}) {
      if (want && stripe_rgb != nullptr) {
        const uint32_t ps = pack_vfs_paint_rgb(*stripe_rgb);
        size_t best_i = SIZE_MAX;
        int best_d = 1 << 30;
        for (size_t i = 0; i < car.colours.size(); ++i) {
          const auto& c = car.colours[i];
          if (!near_rgb(c.rgb, packed, tol) || !c.has_stripe) continue;
          const int dr = int((c.stripe_rgb >> 16u) & 0xffu) - int((ps >> 16u) & 0xffu);
          const int dg = int((c.stripe_rgb >> 8u) & 0xffu) - int((ps >> 8u) & 0xffu);
          const int db = int(c.stripe_rgb & 0xffu) - int(ps & 0xffu);
          const int d2 = dr * dr + dg * dg + db * db;
          if (d2 < best_d) best_d = d2, best_i = i;
        }
        if (best_i != SIZE_MAX) return best_i;
      }
      const auto exact = std::find_if(car.colours.begin(), car.colours.end(), [&](const auto& colour) {
        return near_rgb(colour.rgb, packed, tol) && colour.has_stripe == want;
      });
      if (exact != car.colours.end()) return size_t(exact - car.colours.begin());
    }
  }
  const auto it = std::find_if(car.colours.begin(), car.colours.end(),
                               [packed](const auto& colour) { return colour.rgb == packed; });
  if (it != car.colours.end()) return size_t(it - car.colours.begin());
  if (car.has_race_livery && !car.colours.empty()) {
    const uint32_t target = car.colours[0].rgb;
    const auto near_ch = [](uint32_t a, uint32_t b, uint32_t sh) {
      return std::abs(int((a >> sh) & 0xffu) - int((b >> sh) & 0xffu)) <= 2;
    };
    if (near_ch(packed, target, 16u) && near_ch(packed, target, 8u) && near_ch(packed, target, 0u)) return 0u;
  }
  return SIZE_MAX;
}

std::array<float, 3> vfs_oem_linear_rgb(const cars::bake::Colour& colour) {
  return {srgb_to_linear(float((colour.rgb >> 16u) & 0xffu) / 255.0f),
          srgb_to_linear(float((colour.rgb >> 8u) & 0xffu) / 255.0f),
          srgb_to_linear(float(colour.rgb & 0xffu) / 255.0f)};
}

void apply_vfs_body_paint(Showroom& showroom, const std::array<float, 3>& rgb, cars::PaintFinish finish,
                          int8_t prefer_stripe, const std::array<float, 3>* stripe_rgb, uint8_t oem_color_seq) {
  const size_t index = vfs_oem_colour_index(showroom.car(), rgb, prefer_stripe, stripe_rgb, oem_color_seq);
  const bool has_alt_atlas = index != SIZE_MAX && !showroom.colours()[index].atlas_lod0.empty() &&
                             showroom.colours()[index].atlas_lod0 != "nodamage_lod0.xds" &&
                             showroom.colours()[index].atlas_lod0 != "nodamage.xds";
  const char* atlas_name = (index != SIZE_MAX) ? showroom.colours()[index].atlas_lod0.c_str() : "<custom>";
  std::fprintf(stderr, "ft: body_paint car=%s rgb=(%.3f,%.3f,%.3f) fin=%d pref=%d seq=%u -> idx=%zu atlas=%s\n",
               showroom.car().media_name.c_str(), rgb[0], rgb[1], rgb[2], int(finish), int(prefer_stripe),
               unsigned(oem_color_seq), index, atlas_name);
  if (index != SIZE_MAX && (has_alt_atlas || showroom.car().has_race_livery || finish == cars::PaintFinish::kMetallic ||
                            (finish == cars::PaintFinish::kNormal && !showroom.colours()[index].metallic))) {
    showroom.preview_colour(index);
    return;
  }
  cars::CarPaintSpec spec{};
  spec.body.active = true;
  spec.body.rgb = pack_vfs_paint_rgb(rgb);
  spec.body.finish = finish;
  showroom.set_paint_spec(spec);
}

std::vector<std::array<float, 3>> Showroom::exhaust_tips_local() const {
  if (have_cached_exhaust_tips_) return cached_exhaust_tips_local_;
  const auto tips = exhaust_tips_with_dir_local();
  std::vector<std::array<float, 3>> out;
  out.reserve(tips.size());
  for (const auto& t : tips) out.push_back(t.pos);
  return out;
}

void Showroom::reset_car_load_state() {
  clear_showroom_damage_morphs(this);
  vertices_.clear(), indices_.clear(), draws_.clear(), far_draws_.clear();
  uploaded_triangle_count_ = uploaded_vertex_count_ = 0;
  cached_exhaust_tips_local_.clear(), have_cached_exhaust_tips_ = false;
  for (float& c : camber_rad_) c = 0.0f;
  pending_wheel_ = -1, pending_spins_ = pending_rotor_ = false;
  textures_.clear(), texture_by_key_.clear(), descriptor_by_textures_.clear();
  drawn_parts_.clear(), skipped_parts_.clear();
  {
    std::lock_guard<std::mutex> lock(notes_mutex_);
    notes_.clear();
  }
  have_bounds_ = have_drive_lod1_ = false;
  bounds_min_ = {}, bounds_max_ = {};
  for (auto& rig : cockpit_rigs_) rig = {};
  gauge_calibration_ = {}, car_shader_overrides_ = {}, active_paint_params_ = {};
  car_has_crush_weights_ = has_blur_rim_mesh_ = has_car_dirt_mask_ = has_stock_rim_rgb_ = stripped_baked_driver_ =
      false;
  stock_rim_rgb_[0] = 0.68f, stock_rim_rgb_[1] = 0.70f, stock_rim_rgb_[2] = 0.74f;
  baked_driver_min_ = baked_driver_max_ = driver_hands_offset_ = car_attribs_wheel_pos_ =
      cockpit_wheel_pos_offset_ = {0.0f, 0.0f, 0.0f};
  driver_hands_scale_ = 1.0f, car_attribs_wheel_rot_rad_ = cockpit_wheel_rot_offset_rad_ = 0.0f;
  mirror_origins_ = {std::array<float, 3>{-0.95f, 0.95f, 0.25f}, std::array<float, 3>{0.0f, 1.18f, 0.25f},
                     std::array<float, 3>{0.95f, 0.95f, 0.25f}};
  mirror_origin_valid_ = {false, false, false};
  dmg_front_bumper_detached_ = dmg_rear_bumper_detached_ = dmg_left_mirror_detached_ = dmg_right_mirror_detached_ =
      dmg_wing_detached_ = false;
  for (int k = 0; k < 5; ++k) detached_part_flying_[k] = false, identity(detached_part_xform_[k]);
  dmg_hood_ajar_ = 0.0f, articulated_panels_ = {0.0f, 0.0f, 0.0f, 0.0f}, stock_ = nullptr;
  for (int i = 0; i < 4; ++i) {
    stripe_[i] = 1.0f;
    paint_two_tone_[i] = 0.0f;
    damage_dirt_[i] = 0.0f;
    damage_zones_[i] = 0.0f;
    damage_corners_[i] = 0.0f;
  }
  for (int r = 0; r < 3; ++r) {
    region_two_tone_[r][0] = region_two_tone_[r][1] = region_two_tone_[r][2] = 0.0f;
    region_two_tone_[r][3] = 4.0f;
    region_finish_[r][0] = 0.0f;
    region_finish_[r][1] = 0.25f;
    region_finish_[r][2] = 0.0f;
    region_finish_[r][3] = 0.0f;
  }
  paint_finish_[0] = 0.0f;
  paint_finish_[1] = 0.25f;
  paint_finish_[2] = 0.0f;
  paint_finish_[3] = 0.0f;
}

bool Showroom::assemble_body_and_cockpit_draws(const std::string& car_name, const std::string& desired_exhaust_letter,
                                               std::string& error) {
  const bake::Model* body = nullptr;
  const bake::Model* exterior = nullptr;
  const bake::Model* cockpit = nullptr;
  bool exterior_real = false;
  select_car_models(car_.models, body, exterior, cockpit, exterior_real);
  has_drivable_mesh_ = (cockpit != nullptr);
  if (options_.prefer_lod1 && exterior && exterior_real) {
    body = exterior;
    cockpit = nullptr;
  } else if (!body) {
    body = exterior;
    notes_.push_back("no LOD0 geometry (or only stand-in boxes): drawing the LOD1-5 model");
  }
  if (!body) {
    error = car_name + ": no exterior model";
    return false;
  }

  float identity_m[16];
  identity(identity_m);
  std::set<std::string> body_names, body_real;
  for (const auto& p : body->parts) {
    const std::string nl = lower_ascii(p.name);
    body_names.insert(nl);
    if (!placeholder(p)) body_real.insert(nl);
  }
  std::vector<std::string> body_parts;
  for (const auto& p : body->parts) {
    const std::string n = lower_ascii(p.name);
    if (n == "wheel" || placeholder(p) || is_part_hidden(n, body_real, options_, stock_, desired_exhaust_letter)) {
      skipped_parts_.push_back(body->name + "/" + p.name);
      continue;
    }
    body_parts.push_back(p.name);
  }
#ifdef __ANDROID__
  const bool build_drive_lod1 = !guest_ && !options_.prefer_lod1 && exterior && exterior_real && body != exterior;
#else
  const bool build_drive_lod1 = false;
#endif
  add_model(*body, body_parts, identity_m, car_, 0, -1, build_drive_lod1 ? 1u : 0u);

  std::set<std::string> cockpit_real, split_names;
  if (cockpit) {
    for (const auto& p : cockpit->parts)
      if (!placeholder(p)) cockpit_real.insert(lower_ascii(p.name));
  }
  if (cockpit && !cockpit_real.empty()) {
    if (cockpit_real.count("a_pillar") != 0u) {
      // Exterior `body` black_glass frit (submat 30) duplicates cockpit `a_pillar` and leaks
      // an exterior upper-windshield sun-band tab into cockpit view (e.g. FM3 FOR_Fiesta_09).
      for (auto& d : draws_) {
        if (d.part_name == "body" && uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f) == 30u) {
          d.lod_group = kLodGroupExteriorOnly;
        }
      }
    }
    bool sw_butterfly = false;
    if (const bake::Part* sw = find_cockpit_part(*cockpit, "steering_wheel")) {
      extract_steering_wheel_rig(*sw, cockpit_rigs_[0].pivot, cockpit_rigs_[0].axis, cockpit_rigs_[0].radius,
                                 cockpit_rigs_[0].valid, sw_butterfly);
      set_driver_butterfly_wheel(this, sw_butterfly);
    }
    static constexpr const char* kGauges[5] = {"speed", "tach", "fuel", "boost", "power"};
    for (int g = 0; g < 5; ++g) {
      const bake::Part* pmin = find_cockpit_part(*cockpit, std::string(kGauges[g]) + "_min");
      const bake::Part* pmid = find_cockpit_part(*cockpit, std::string(kGauges[g]) + "_mid");
      const bake::Part* pmax = find_cockpit_part(*cockpit, std::string(kGauges[g]) + "_max");
      if (!pmin || !pmax) continue;
      auto& rig = cockpit_rigs_[size_t(g + 1)];
      extract_gauge_needle_rig(*pmin, pmid, *pmax, rig.pivot, rig.axis, rig.ang_mid, rig.ang_max, rig.valid);
    }
    const auto* ext_parts = (exterior && body != exterior) ? &exterior->parts : nullptr;
    auto split = partition_cockpit_exterior_parts(
        cockpit->parts, ext_parts, body_names, body_real, [](const bake::Part& p) { return placeholder(p); },
        [&](const std::string& n) { return is_part_hidden(n, cockpit_real, options_, stock_, desired_exhaust_letter); },
        &skipped_parts_, cockpit->name);
    split_names = std::move(split.split_lower_names);
    if (!split.shared_cockpit_parts.empty())
      add_model(*cockpit, split.shared_cockpit_parts, identity_m, car_, 0, -1, build_drive_lod1 ? 3u : 0u);
    if (!split.cockpit_only_parts.empty())
      add_model(*cockpit, split.cockpit_only_parts, identity_m, car_, 0, -1, kLodGroupCockpitOnly);
    if (!split.exterior_only_parts.empty())
      add_model(*exterior, split.exterior_only_parts, identity_m, car_, 0, -1, kLodGroupExteriorOnly);
  } else {
    notes_.push_back("no cockpit geometry: interior from the body model only");
  }
  if (exterior && body != exterior) {
    const auto fill = collect_stand_in_parts(*body, cockpit, *exterior, body_names, body_real, cockpit_real,
                                             split_names, options_, stock_, desired_exhaust_letter);
    if (!fill.empty()) {
      notes_.push_back(std::to_string(fill.size()) + " stand-in parts drawn from the LOD1-5 model");
      add_model(*exterior, fill, identity_m, car_, 0, -1, build_drive_lod1 ? 1u : 0u);
    }
  }
  if (build_drive_lod1) {
    std::set<std::string> ext_real;
    for (const auto& p : exterior->parts) {
      if (!placeholder(p)) ext_real.insert(lower_ascii(p.name));
    }
    std::vector<std::string> ext_parts;
    std::set<std::string> ext_added;
    for (const auto& p : exterior->parts) {
      const std::string n = lower_ascii(p.name);
      if (n == "wheel" || iends_with_ascii(n, "_mid") || iends_with_ascii(n, "_max") || placeholder(p) ||
          is_part_hidden(n, ext_real, options_, stock_, desired_exhaust_letter) || !ext_added.insert(n).second) {
        continue;
      }
      ext_parts.push_back(p.name);
    }
    const size_t before_lod1 = draws_.size();
    add_model(*exterior, ext_parts, identity_m, car_, 0, 1, 2u);
    have_drive_lod1_ = (draws_.size() > before_lod1);
  }
  return true;
}

bool Showroom::load_from_bakes(cars::bake::Bake car, cars::bake::Bake wheel, cars::bake::Bake tyre,
                               cars::bake::Bake tyre_textures, cars::bake::Bake shared, const ShowroomOptions& options,
                               std::string& error) {
  options_ = options;
  reset_car_load_state();
  shader_settings_ = {};
  bool has_rear_wing_anim = false;
  bool has_headlight_anim = false;
  bool has_engine_vent_anim = false;
  if (const auto* paint = VfsCarPaintScope::get(options)) {
    shader_settings_ = paint->settings;
    car_shader_overrides_ = paint->overrides;
    set_driver_attribs(this, paint->driver_attribs);
    driver_hands_scale_ = paint->driver_attribs.driver_hands_scale;
    has_rear_wing_anim = paint->has_rear_wing_anim;
    has_headlight_anim = paint->has_headlight_anim;
    has_engine_vent_anim = paint->has_engine_vent_anim;
  } else {
    set_driver_attribs(this, CarDriverAttribs{});
  }
  car_ = std::move(car);
  wheel_ = std::move(wheel);
  tyre_ = std::move(tyre);
  tyre_textures_ = std::move(tyre_textures);
  shared_ = std::move(shared);
  if (tyre_textures_.textures.empty() && !tyre_.textures.empty()) tyre_textures_ = tyre_;

  const bake::CarInfo& info = car_.car;
  if (options_.colour < info.colours.size()) {
    paint_finish_[0] = info.colours[options_.colour].metallic ? 1.0f : 0.0f;
  }
  const std::array<int64_t, 2> stock_rim_in = {info.rim_inches[0], info.rim_inches[1]};
  const std::array<int64_t, 2> stock_width_mm = {info.tyre_width_mm[0], info.tyre_width_mm[1]};
  const std::array<int64_t, 2> stock_aspect = {info.tyre_aspect[0], info.tyre_aspect[1]};
  const std::array<bake::Model, 2> empty_models{};
  const std::array<bool, 2> no_upg{false, false};
  return assemble_loaded_bakes(lower_ascii(info.media_name), has_rear_wing_anim, has_headlight_anim,
                               has_engine_vent_anim, empty_models, no_upg, empty_models, no_upg, stock_rim_in,
                               stock_width_mm, stock_aspect, error);
}

bool Showroom::assemble_loaded_bakes(const std::string& car_name, bool has_rear_wing_anim, bool has_headlight_anim,
                                     bool has_engine_vent_anim, const std::array<cars::bake::Model, 2>& upg_rotor,
                                     const std::array<bool, 2>& has_upg_rotor,
                                     const std::array<cars::bake::Model, 2>& upg_caliper,
                                     const std::array<bool, 2>& has_upg_caliper,
                                     const std::array<int64_t, 2>& stock_rim_in,
                                     const std::array<int64_t, 2>& stock_width_mm,
                                     const std::array<int64_t, 2>& stock_aspect, std::string& error) {
  const bake::CarInfo& info = car_.car;
  const cars::VisualSetup& vis = options_.visual;
  textures_.push_back({nullptr, "@white"});
  textures_.push_back({nullptr, "@black"});

  stock_ = nullptr;
  for (const auto& s : info.stock_rows) {
    if (s.known && (options_.car_id == 0 ? s.car_id == info.car_id : s.car_id == options_.car_id)) stock_ = &s;
  }
  if (options_.car_id != 0 && !stock_) {
    notes_.push_back("no stock row for car " + std::to_string(options_.car_id) + " in the bake");
  }
  if (!stock_ && !vis.active) notes_.push_back("no stock parts baked: hiding variants by letter (first real letter)");

  std::string desired_exhaust = "a";
  if (vis.active && !vis.has_exhaust_override) {
    for (const auto& sp : vis.shown_parts) {
      if (sp.size() == 8 && istarts_with_ascii(sp, "bumperr") && sp[7] >= 'a' && sp[7] <= 'z') {
        desired_exhaust = sp.substr(7, 1);
        break;
      }
    }
  }
  if (!assemble_body_and_cockpit_draws(car_name, desired_exhaust, error)) return false;
  tag_animated_car_draws(has_rear_wing_anim, has_headlight_anim, has_engine_vent_anim);

  const float cp = std::cos(info.pitch), sp = std::sin(info.pitch);
  const float pose[16] = {1, 0, 0, 0, 0, cp, sp, 0, 0, sp, -cp, 0, 0, -cp * info.lift, -sp * info.lift, 1};
  std::memcpy(body_to_model_, pose, sizeof pose);
  for (int c = 0; c < 4; ++c) {
    const size_t axle = c < 2 ? 0u : 1u;
    const bool right = (c % 2) == 1;
    camber_rad_[c] = vis.active ? (right ? -vis.camber_rad[axle] : vis.camber_rad[axle]) : 0.0f;
  }
  assemble_brake_draws(pose, upg_rotor, has_upg_rotor, upg_caliper, has_upg_caliper);
  assemble_wheel_and_tyre_draws(stock_rim_in, stock_width_mm, stock_aspect);
  if (draws_.empty()) {
    error = car_name + ": nothing to draw";
    return false;
  }
  finalize_car_draw_metadata();
  return true;
}

void Showroom::set_articulated_panels(float hood_open, float door_l_open, float door_r_open, float trunk_open) {
  const std::array<float, 4> next{
      std::clamp(hood_open, 0.0f, 1.0f),
      std::clamp(door_l_open, 0.0f, 1.0f),
      std::clamp(door_r_open, 0.0f, 1.0f),
      std::clamp(trunk_open, 0.0f, 1.0f),
  };
  if (next == articulated_panels_) return;
  articulated_panels_ = next;
  for (std::vector<Draw>* list : {&draws_, &far_draws_}) {
    for (auto& d : *list) {
      if (d.anim_part != 11 && d.anim_part != 13 && d.anim_part != 14 && d.anim_part != 15) continue;
      apply_panel_transform_to_draw(d.anim_part, d.part_min, d.part_max, d.centre, d.rest_model, next, d.push.model);
    }
  }
}

}  // namespace carview
