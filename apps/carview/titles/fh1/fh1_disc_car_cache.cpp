// FH1 direct-from-disc car/wheel/tyre/shared LRU cache and Showroom disc discovery hooks.
#include "titles/fh1/fh1_disc_car_cache.h"

#include <set>

#include "cars/bake.h"
#include "cars/sources.h"
#include "fh1data/carbin.h"
#include "render/car_shadow_spans.h"
#include "shift/core/string_utils.h"
#include "showroom_internal.h"

namespace carview {

using shift::core::lower_ascii;

Fh1DiscCarCache& Fh1DiscCarCache::instance() {
  static Fh1DiscCarCache cache;
  return cache;
}

void Fh1DiscCarCache::set_root(const std::filesystem::path& game_root, const std::filesystem::path& state_root) {
  std::lock_guard<std::mutex> lock(mu_);
  if (game_root_ == game_root && state_root_ == state_root) return;
  game_root_ = game_root;
  state_root_ = state_root;
  reset_locked();
}

std::filesystem::path Fh1DiscCarCache::configured_game_root() const {
  std::lock_guard<std::mutex> lock(mu_);
  return game_root_;
}

bool Fh1DiscCarCache::discover_cars(const std::filesystem::path& game_root, const std::filesystem::path& state_root,
                                    std::map<int64_t, std::string>& out_ids, std::vector<std::string>& out_media,
                                    std::string* error) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!ensure_init_locked(game_root, state_root, error)) return false;
  out_ids.clear();
  out_media.clear();
  std::set<std::string> media_set;
  for (const auto& [key, row] : chosen_) {
    if (!install_.find_car(row->media_name)) continue;
    media_set.insert(key);
    for (const cars::CarRow* r : all_rows_[key]) {
      out_ids[r->id] = r->media_name;
    }
  }
  out_media.assign(media_set.begin(), media_set.end());
  return !out_media.empty();
}

bool Fh1DiscCarCache::load_car(const std::filesystem::path& game_root, const std::string& car_name, int64_t car_id,
                               cars::bake::Bake& out, std::string* error) {
  const std::string key = lower_ascii(car_name);
  const std::string cache_key = (car_id != 0) ? (key + "#" + std::to_string(car_id)) : key;
  cars::FolderRef ref;
  cars::CarRow chosen_row;
  std::vector<cars::bake::StockRow> stock_rows;
  std::string own_tyre;
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (!ensure_init_locked(game_root, state_root_, error)) return false;
    if (auto hit = lru_get(car_lru_, car_lru_map_, cache_key)) {
      out = *hit;
      return true;
    }
    const cars::CarRow* primary = nullptr;
    if (car_id != 0) {
      if (auto ait = all_rows_.find(key); ait != all_rows_.end()) {
        for (const cars::CarRow* r : ait->second) {
          if (r && r->id == car_id) {
            primary = r;
            break;
          }
        }
      }
    }
    if (!primary) {
      auto it = chosen_.find(key);
      if (it == chosen_.end() || !it->second) {
        if (error) *error = "car '" + car_name + "' not found in game database";
        return false;
      }
      primary = it->second;
    }
    auto found = install_.find_car(primary->media_name);
    if (!found) {
      if (error) *error = "car folder '" + primary->media_name + "' not found on disc";
      return false;
    }
    ref = *found;
    chosen_row = *primary;
    stock_rows.push_back(
        {primary->id, primary->stock_parts, primary->removed_parts, primary->race_livery, primary->has_stock_body});
    if (auto ait = all_rows_.find(key); ait != all_rows_.end()) {
      for (const cars::CarRow* r : ait->second) {
        if (r != primary) {
          stock_rows.push_back({r->id, r->stock_parts, r->removed_parts, r->race_livery, r->has_stock_body});
        }
      }
    }
    const std::string candidate_tyre = std::string(cars::kTyreTextures) + key;
    if (install_.find_wheel(candidate_tyre)) own_tyre = candidate_tyre;
  }

  auto decoded = std::make_shared<cars::bake::Bake>();
  std::string err;
  if (!cars::bake_car(ref, chosen_row, *decoded, &err)) {
    if (error) *error = err;
    return false;
  }
  if (!own_tyre.empty()) {
    decoded->car.tyre_media = own_tyre;
    decoded->car.tyre_texture_media = own_tyre;
  }
  decoded->car.stock_rows = std::move(stock_rows);
  {
    std::lock_guard<std::mutex> lock(mu_);
    lru_put(car_lru_, car_lru_map_, cache_key, decoded, kMaxCachedCars);
  }
  out = *decoded;
  return true;
}

bool Fh1DiscCarCache::load_wheel(const std::filesystem::path& game_root, const std::string& wheel_media, bool tyre,
                                 cars::bake::Bake& out, std::string* error) {
  const std::string key = lower_ascii(wheel_media);
  const std::string cache_key = (tyre ? "t:" : "w:") + key;
  cars::FolderRef ref;
  bool have_ref = false;
  std::filesystem::path eff_root;
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (ensure_init_locked(game_root, state_root_, nullptr)) {
      if (auto hit = lru_get(wheel_lru_, wheel_lru_map_, cache_key)) {
        out = *hit;
        return true;
      }
      if (auto found = install_.find_wheel(key)) {
        ref = *found;
        have_ref = true;
      }
    }
    eff_root = !game_root.empty() ? game_root : game_root_;
  }

  auto decoded = std::make_shared<cars::bake::Bake>();
  std::string err;
  bool ok = false;
  if (have_ref) {
    ok = cars::bake_wheel(ref, tyre, *decoded, &err);
  } else if (!eff_root.empty()) {
    ok = cars::load_wheel_from_disc(eff_root, wheel_media, tyre, *decoded, &err);
  } else {
    err = "no game root for wheel " + wheel_media;
  }
  if (!ok) {
    if (error) *error = err;
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(mu_);
    lru_put(wheel_lru_, wheel_lru_map_, cache_key, decoded, kMaxCachedWheels);
  }
  out = *decoded;
  return true;
}

bool Fh1DiscCarCache::load_shared(const std::filesystem::path& game_root, cars::bake::Bake& out, std::string* error) {
  cars::FolderRef ref;
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (!ensure_init_locked(game_root, state_root_, error)) return false;
    if (shared_bake_) {
      out = *shared_bake_;
      return true;
    }
    auto it = install_.base_cars.find("shared");
    if (it == install_.base_cars.end()) {
      if (error) *error = "no media/cars/Shared.zip on disc";
      return false;
    }
    ref = it->second;
  }

  auto decoded = std::make_shared<cars::bake::Bake>();
  std::string err;
  if (!cars::bake_shared(ref, *decoded, &err)) {
    if (error) *error = err;
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (!shared_bake_) shared_bake_ = decoded;
    out = *shared_bake_;
  }
  return true;
}

bool Fh1DiscCarCache::find_car_ref(const std::filesystem::path& game_root, const std::string& car_name,
                                   cars::FolderRef& out) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!ensure_init_locked(game_root, state_root_, nullptr)) return false;
  auto ref = install_.find_car(car_name);
  if (!ref) return false;
  out = *ref;
  return true;
}

std::shared_ptr<const cars::bake::Bake> Fh1DiscCarCache::lru_get(LruList& lru, LruMap& map, const std::string& key) {
  auto it = map.find(key);
  if (it == map.end()) return nullptr;
  lru.splice(lru.begin(), lru, it->second);
  return it->second->second;
}

void Fh1DiscCarCache::lru_put(LruList& lru, LruMap& map, const std::string& key,
                              std::shared_ptr<const cars::bake::Bake> val, size_t max_entries) {
  auto it = map.find(key);
  if (it != map.end()) {
    it->second->second = std::move(val);
    lru.splice(lru.begin(), lru, it->second);
    return;
  }
  lru.emplace_front(key, std::move(val));
  map[key] = lru.begin();
  while (lru.size() > max_entries) {
    map.erase(lru.back().first);
    lru.pop_back();
  }
}

void Fh1DiscCarCache::reset_locked() {
  initialized_ = false;
  install_ = {};
  db_ = {};
  chosen_.clear();
  all_rows_.clear();
  shared_bake_.reset();
  wheel_lru_.clear();
  wheel_lru_map_.clear();
  car_lru_.clear();
  car_lru_map_.clear();
}

bool Fh1DiscCarCache::ensure_init_locked(const std::filesystem::path& req_game, const std::filesystem::path& req_state,
                                         std::string* error) {
  const std::filesystem::path eff_game = !req_game.empty() ? req_game : game_root_;
  const std::filesystem::path eff_state = !req_state.empty() ? req_state : state_root_;
  if (eff_game.empty()) {
    if (error) *error = "no game root configured for direct-from-disc loading";
    return false;
  }
  if (initialized_ && game_root_ == eff_game && state_root_ == eff_state) return true;
  reset_locked();
  game_root_ = eff_game;
  state_root_ = eff_state;
  std::string err;
  if (!cars::discover_install(game_root_, state_root_, "", install_, &err) ||
      !cars::load_database(install_, db_, &err)) {
    if (error) *error = err;
    return false;
  }
  for (const auto& r : db_.cars) {
    const std::string key = cars::lower(r.media_name);
    auto& slot = chosen_[key];
    if (!slot || (r.selectable && !slot->selectable)) slot = &r;
    all_rows_[key].push_back(&r);
  }
  initialized_ = true;
  return true;
}

bool open_disc_car_folder(const std::filesystem::path& game_root, const std::string& car_name, cars::Folder& out) {
  cars::FolderRef ref;
  if (!game_root.empty() && Fh1DiscCarCache::instance().find_car_ref(game_root, car_name, ref)) {
    if (out.open(ref, nullptr)) return true;
  }
  if (!game_root.empty() && !car_name.empty()) {
    const std::string car_l = lower_ascii(car_name);
    std::filesystem::path zip_path = game_root / "media" / "cars" / (car_l + ".zip");
    if (!std::filesystem::exists(zip_path)) zip_path = game_root / "media" / "cars" / (car_name + ".zip");
    if (std::filesystem::exists(zip_path)) {
      cars::FolderRef fallback;
      fallback.kind = cars::FolderRef::Kind::kArchive;
      fallback.path = zip_path;
      fallback.name = car_name;
      if (out.open(fallback, nullptr)) return true;
    }
  }
  return false;
}

void Showroom::set_disc_root(const std::filesystem::path& game_root, const std::filesystem::path& state_root) {
  Fh1DiscCarCache::instance().set_root(game_root, state_root);
}

bool Showroom::discover_disc_cars(const std::filesystem::path& game_root, const std::filesystem::path& state_root,
                                  std::map<int64_t, std::string>& out_ids, std::vector<std::string>& out_media,
                                  std::string* error) {
  return Fh1DiscCarCache::instance().discover_cars(game_root, state_root, out_ids, out_media, error);
}

bool Showroom::reload_car(const std::filesystem::path& bake_dir, const std::string& car, const ShowroomOptions& options,
                          std::string& error) {
  if (!r_.device_ || !sampler_ || !material_layout_) {
    error = "showroom not uploaded";
    return false;
  }
  if (!load(bake_dir, car, options, error)) return false;
#ifdef __ANDROID__
  const bool skip_interior_sh = true;
#else
  const bool skip_interior_sh = false;
#endif
  const auto& ssrc = !far_draws_.empty() ? far_draws_ : draws_;
  rebuild_car_shadow_spans(ssrc, indices_, guest_, have_drive_lod1_, skip_interior_sh, shadow_body_first_,
                           shadow_body_count_, shadow_body_model_, shadow_wheel_slices_);
  return upload_reloaded_car_gpu(error);
}

void Showroom::load_car_lamps(const std::filesystem::path& game_root, const std::string& car) {
  lamp_points_.clear();
  lamp_colors_ = drive::LampColorTable{};
  if (game_root.empty() || car.empty()) return;
  cars::Folder folder;
  if (!open_disc_car_folder(game_root, car, folder)) return;
  for (const auto& name : folder.names()) {
    const std::string ml = lower(name);
    const size_t slash = ml.find_last_of("/\\");
    const std::string base = (slash == std::string::npos) ? ml : ml.substr(slash + 1);
    if (base == "shadersettings.xml") {
      std::vector<uint8_t> data;
      if (folder.read(name, data, nullptr)) {
        const std::string xml(reinterpret_cast<const char*>(data.data()), data.size());
        lamp_colors_.load_shader_settings_xml(xml);
      }
    } else if (ends_with(ml, ".carbin") && base.rfind("stripped_", 0) != 0 &&
               ml.find("_cockpit") == std::string::npos && ml.find("_lod0") == std::string::npos &&
               ml.find("_damage") == std::string::npos && lamp_points_.empty()) {
      std::vector<uint8_t> data;
      if (folder.read(name, data, nullptr)) {
        auto pts = fh1::parse_carbin_lamp_points(data);
        if (!pts.empty()) lamp_points_ = std::move(pts);
      }
    }
  }
  if (lamp_points_.empty()) {
    for (const auto& name : folder.names()) {
      const std::string ml = lower(name);
      if (ends_with(ml, ".carbin")) {
        std::vector<uint8_t> data;
        if (folder.read(name, data, nullptr)) {
          auto pts = fh1::parse_carbin_lamp_points(data);
          if (!pts.empty()) {
            lamp_points_ = std::move(pts);
            break;
          }
        }
      }
    }
  }
}

}  // namespace carview
