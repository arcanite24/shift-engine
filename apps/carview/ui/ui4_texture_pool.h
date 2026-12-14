#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace carview {

// Frame-safe dedicated UI4 texture slot allocator with 4-frame deferred GPU retirement.
// Completely isolated from ui.cpp's legacy (2048..4096) scratch atlas quadrant so UI4
// evictions never cause GPU use-after-free or mid-frame atlas wipes.
class Ui4TexturePoolCore {
 public:
  static constexpr uint32_t kDefaultWhiteSlot = 0u;
  static constexpr uint32_t kDefaultCapacity = 512u;
  static constexpr uint64_t kRetireFrames = 4u;

  struct SlotInfo {
    uint32_t slot = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint64_t last_used_frame = 0;
    uint64_t generation = 0;
    bool occupied = false;
    bool retiring = false;
    std::string key;
  };

  explicit Ui4TexturePoolCore(uint32_t capacity = kDefaultCapacity);

  void reset();
  void begin_frame(uint64_t frame_index, std::vector<uint32_t>* out_reclaimed_slots = nullptr);

  // Looks up an already-resident key and touches its LRU frame. Returns kDefaultWhiteSlot if absent.
  uint32_t lookup(std::string_view key, uint64_t frame_index);

  // Acquires a free slot (or retires the LRU slot if full) for `key`.
  // Returns 0 (kDefaultWhiteSlot) if every non-default slot is either in-use this frame or retiring.
  uint32_t allocate(std::string_view key, uint32_t width, uint32_t height, uint64_t frame_index,
                    bool* out_newly_allocated = nullptr);

  // Marks a key's slot for 4-frame deferred retirement.
  bool release(std::string_view key, uint64_t frame_index);

  uint32_t capacity() const { return static_cast<uint32_t>(slots_.size()); }
  size_t resident_count() const { return key_to_slot_.size(); }
  size_t retiring_count() const { return retire_queue_.size(); }
  const SlotInfo* slot_info(uint32_t slot) const { return slot < slots_.size() ? &slots_[slot] : nullptr; }

 private:
  struct RetiredEntry {
    uint32_t slot = 0;
    uint64_t retire_at_frame = 0;
  };

  std::vector<SlotInfo> slots_;
  std::unordered_map<std::string, uint32_t> key_to_slot_;
  std::vector<uint32_t> free_slots_;
  std::deque<RetiredEntry> retire_queue_;
  uint64_t next_gen_ = 1u;
};

}  // namespace carview
