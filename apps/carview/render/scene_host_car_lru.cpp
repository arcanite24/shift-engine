// Explicit GPU-side car-asset LRU eviction for SceneHost (prevents Autovista *_SLOD VRAM OOM).
#include "render/scene_host.h"

#include <algorithm>

#include "render/scene_host_guest_cloner.h"

namespace carview {

size_t SceneHost::evict_car_asset(size_t asset_index) {
  if (asset_index >= cars_.size()) return 0u;
  auto& slot = cars_[asset_index];
  if (slot.evicted) return 0u;
  if (asset_index == primary_asset_idx_) return 0u;

  bool released_gpu = false;
  if (!slot.guests.empty()) {
    for (auto& g : slot.guests) {
      if (g) {
        g->skip_wait_idle_on_destroy();
        released_gpu = true;
      }
    }
    if (primary_) {
      auto doomed = std::make_shared<std::vector<std::unique_ptr<Showroom>>>(std::move(slot.guests));
      primary_->retire([doomed = std::move(doomed)]() mutable { doomed.reset(); });
    } else {
      r_.wait_idle();
      slot.guests.clear();
    }
  }
  if (slot.bakes) {
    if (primary_) {
      auto doomed_bakes = std::move(slot.bakes);
      primary_->retire([doomed_bakes = std::move(doomed_bakes)]() mutable { doomed_bakes.reset(); });
    } else {
      slot.bakes.reset();
    }
    released_gpu = true;
  }
  slot.pending_guest_clones = 0u;
  slot.has_custom_livery = false;
  slot.custom_livery_rgba.clear();
  slot.custom_livery_rgba.shrink_to_fit();
  slot.has_digital_gauge = false;
  slot.digital_gauge_bytes.clear();
  slot.digital_gauge_bytes.shrink_to_fit();
  slot.has_voxel_damage = false;
  slot.voxel_damage.reset();
  slot.evicted = true;
  return released_gpu ? 1u : 1u;
}

size_t SceneHost::evict_unused_car_assets(std::span<const size_t> keep_indices) {
  if (cars_.empty()) return 0u;
  auto is_kept = [&](size_t idx) {
    return std::find(keep_indices.begin(), keep_indices.end(), idx) != keep_indices.end();
  };

  bool any_gpu_wait = false;
  for (size_t i = 0u; i < cars_.size(); ++i) {
    if (cars_[i].evicted || is_kept(i)) continue;
    if (!cars_[i].guests.empty() || i == primary_asset_idx_) {
      any_gpu_wait = true;
      break;
    }
  }
  if (any_gpu_wait) {
    if (primary_) primary_->set_instances({});
    else
      r_.wait_idle();
  }

  auto doomed_guests = std::make_shared<std::vector<std::unique_ptr<Showroom>>>();
  auto doomed_bakes = std::make_shared<std::vector<std::shared_ptr<carview::SharedCarBakes>>>();
  size_t evicted_count = 0u;
  for (size_t i = 0u; i < cars_.size(); ++i) {
    if (cars_[i].evicted || is_kept(i)) continue;
    auto& slot = cars_[i];
    if (i == primary_asset_idx_) {
      primary_asset_idx_ = SIZE_MAX;
      if (primary_) primary_->set_draw_car(false);
    }
    for (auto& g : slot.guests) {
      if (g) {
        g->skip_wait_idle_on_destroy();
        if (primary_) doomed_guests->push_back(std::move(g));
      }
    }
    slot.guests.clear();
    if (slot.bakes) {
      if (primary_)
        doomed_bakes->push_back(std::move(slot.bakes));
      else
        slot.bakes.reset();
    }
    slot.pending_guest_clones = 0u;
    slot.has_custom_livery = false;
    slot.custom_livery_rgba.clear();
    slot.custom_livery_rgba.shrink_to_fit();
    slot.has_digital_gauge = false;
    slot.digital_gauge_bytes.clear();
    slot.digital_gauge_bytes.shrink_to_fit();
    slot.has_voxel_damage = false;
    slot.voxel_damage.reset();
    slot.evicted = true;
    ++evicted_count;
  }
  if (primary_ && (!doomed_guests->empty() || !doomed_bakes->empty())) {
    primary_->retire([doomed_guests = std::move(doomed_guests), doomed_bakes = std::move(doomed_bakes)]() mutable {
      doomed_guests.reset();
      doomed_bakes.reset();
    });
  }
  return evicted_count;
}

size_t SceneHost::resident_car_asset_count() const {
  size_t count = 0u;
  for (const auto& slot : cars_) {
    if (!slot.evicted) ++count;
  }
  return count;
}

}  // namespace carview
