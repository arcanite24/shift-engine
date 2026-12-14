#include "ui/ui4_texture_pool.h"

#include <algorithm>
#include <limits>

#include "shift/core/string_utils.h"

namespace carview {

Ui4TexturePoolCore::Ui4TexturePoolCore(uint32_t capacity) {
  const uint32_t cap = std::max<uint32_t>(2u, capacity);
  slots_.resize(cap);
  reset();
}

void Ui4TexturePoolCore::reset() {
  key_to_slot_.clear();
  free_slots_.clear();
  retire_queue_.clear();
  next_gen_ = 1u;
  for (uint32_t i = 0; i < static_cast<uint32_t>(slots_.size()); ++i) {
    slots_[i] = SlotInfo{};
    slots_[i].slot = i;
  }
  slots_[kDefaultWhiteSlot].occupied = true;
  slots_[kDefaultWhiteSlot].width = 1u;
  slots_[kDefaultWhiteSlot].height = 1u;
  slots_[kDefaultWhiteSlot].key = "__default_white__";
  free_slots_.reserve(slots_.size() - 1u);
  for (uint32_t i = static_cast<uint32_t>(slots_.size()) - 1u; i >= 1u; --i) {
    free_slots_.push_back(i);
  }
}

void Ui4TexturePoolCore::begin_frame(uint64_t frame_index, std::vector<uint32_t>* out_reclaimed_slots) {
  while (!retire_queue_.empty() && retire_queue_.front().retire_at_frame <= frame_index) {
    const uint32_t s = retire_queue_.front().slot;
    retire_queue_.pop_front();
    if (s == kDefaultWhiteSlot || s >= slots_.size()) continue;
    slots_[s].occupied = false;
    slots_[s].retiring = false;
    slots_[s].key.clear();
    slots_[s].width = 0u;
    slots_[s].height = 0u;
    free_slots_.push_back(s);
    if (out_reclaimed_slots) out_reclaimed_slots->push_back(s);
  }
}

uint32_t Ui4TexturePoolCore::lookup(std::string_view key, uint64_t frame_index) {
  const std::string norm = shift::core::lower_ascii(key);
  const auto it = key_to_slot_.find(norm);
  if (it == key_to_slot_.end()) return kDefaultWhiteSlot;
  slots_[it->second].last_used_frame = frame_index;
  return it->second;
}

uint32_t Ui4TexturePoolCore::allocate(std::string_view key, uint32_t width, uint32_t height, uint64_t frame_index,
                                      bool* out_newly_allocated) {
  if (out_newly_allocated) *out_newly_allocated = false;
  const std::string norm = shift::core::lower_ascii(key);
  if (norm.empty()) return kDefaultWhiteSlot;

  if (const auto it = key_to_slot_.find(norm); it != key_to_slot_.end()) {
    slots_[it->second].last_used_frame = frame_index;
    return it->second;
  }

  if (free_slots_.empty()) {
    // Evict the oldest resident slot NOT touched in the last kRetireFrames frames (safe immediate retire),
    // or schedule LRU retirement and return fallback white until reclaimed.
    uint32_t lru_slot = 0u;
    uint64_t oldest_frame = std::numeric_limits<uint64_t>::max();
    for (uint32_t i = 1u; i < static_cast<uint32_t>(slots_.size()); ++i) {
      if (!slots_[i].occupied || slots_[i].retiring) continue;
      if (slots_[i].last_used_frame < oldest_frame) {
        oldest_frame = slots_[i].last_used_frame;
        lru_slot = i;
      }
    }
    if (lru_slot == 0u) return kDefaultWhiteSlot;
    key_to_slot_.erase(slots_[lru_slot].key);
    if (frame_index >= oldest_frame + kRetireFrames) {
      slots_[lru_slot].occupied = false;
      slots_[lru_slot].retiring = false;
      slots_[lru_slot].key.clear();
      free_slots_.push_back(lru_slot);
    } else {
      slots_[lru_slot].retiring = true;
      retire_queue_.push_back({lru_slot, frame_index + kRetireFrames});
      return kDefaultWhiteSlot;
    }
  }

  const uint32_t slot = free_slots_.back();
  free_slots_.pop_back();
  auto& info = slots_[slot];
  info.occupied = true;
  info.retiring = false;
  info.width = width;
  info.height = height;
  info.last_used_frame = frame_index;
  info.generation = next_gen_++;
  info.key = norm;
  key_to_slot_[norm] = slot;
  if (out_newly_allocated) *out_newly_allocated = true;
  return slot;
}

bool Ui4TexturePoolCore::release(std::string_view key, uint64_t frame_index) {
  const std::string norm = shift::core::lower_ascii(key);
  const auto it = key_to_slot_.find(norm);
  if (it == key_to_slot_.end()) return false;
  const uint32_t slot = it->second;
  key_to_slot_.erase(it);
  if (slot == kDefaultWhiteSlot || slot >= slots_.size()) return false;
  slots_[slot].retiring = true;
  retire_queue_.push_back({slot, frame_index + kRetireFrames});
  return true;
}

}  // namespace carview
