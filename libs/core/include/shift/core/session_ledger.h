// Lock-free cold-path missing-asset and fallback ledger shared across render and audio engines.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace shift::core {

struct SessionLedgerEntry {
  uint32_t category = 0u;
  uint32_t count = 0u;
  uint64_t first_frame = 0u;
  uint64_t last_frame = 0u;
  int32_t car_id = 0;
  float world_pos[3]{};
  char key[128]{};
  char detail[128]{};
};

class SessionLedger {
 public:
  static constexpr size_t kMaxUniqueEntries = 4096u;

  bool enabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }

  void set_enabled(bool on) noexcept { enabled_.store(on, std::memory_order_release); }

  void clear() {
    std::lock_guard<std::mutex> lock(mu_);
    entries_.clear();
    dirty_.clear();
    index_by_key_.clear();
    dropped_overflow_.store(0u, std::memory_order_relaxed);
  }

  void set_frame_context(uint64_t frame_seq, const float world_pos[3], int32_t car_id) {
    if (!enabled()) return;
    std::lock_guard<std::mutex> lock(mu_);
    ctx_frame_seq_ = frame_seq;
    ctx_car_id_ = car_id;
    if (world_pos) {
      ctx_world_pos_[0] = world_pos[0];
      ctx_world_pos_[1] = world_pos[1];
      ctx_world_pos_[2] = world_pos[2];
    }
  }

  void record(uint32_t category, std::string_view key, std::string_view detail, uint64_t frame_seq,
              const float* world_pos = nullptr, int32_t car_id = 0) {
    if (!enabled() || category == 0u) return;
    std::lock_guard<std::mutex> lock(mu_);
    record_locked(category, key, detail, frame_seq, world_pos, car_id);
  }

  void record_in_context(uint32_t category, std::string_view key, std::string_view detail) {
    if (!enabled() || category == 0u) return;
    std::lock_guard<std::mutex> lock(mu_);
    record_locked(category, key, detail, ctx_frame_seq_, ctx_world_pos_.data(), ctx_car_id_);
  }

  size_t drain(std::vector<SessionLedgerEntry>& out, size_t max_items) {
    out.clear();
    if (max_items == 0u) return 0u;
    std::lock_guard<std::mutex> lock(mu_);
    out.reserve(std::min(max_items, entries_.size()));
    for (size_t i = 0; i < entries_.size() && out.size() < max_items; ++i) {
      if (!dirty_[i]) continue;
      out.push_back(entries_[i]);
      dirty_[i] = 0u;
    }
    return out.size();
  }

  uint64_t dropped_overflow() const noexcept { return dropped_overflow_.load(std::memory_order_relaxed); }

  size_t unique_count() const {
    std::lock_guard<std::mutex> lock(mu_);
    return entries_.size();
  }

 private:
  static void copy_cstr(char* dst, size_t cap, std::string_view src) noexcept {
    if (!dst || cap == 0u) return;
    const size_t n = std::min(src.size(), cap - 1u);
    if (n > 0u) std::memcpy(dst, src.data(), n);
    dst[n] = '\0';
  }

  static std::string make_lookup_key(uint32_t category, std::string_view key) {
    const size_t n = std::min(key.size(), size_t(127u));
    std::string out;
    out.reserve(12u + n);
    out.append(std::to_string(category));
    out.push_back('\x1f');
    out.append(key.data(), n);
    return out;
  }

  void record_locked(uint32_t category, std::string_view key, std::string_view detail, uint64_t frame_seq,
                     const float* world_pos, int32_t car_id) {
    const std::string_view eff_key = key.empty() ? std::string_view("<unnamed>") : key;
    const std::string lookup = make_lookup_key(category, eff_key);
    auto it = index_by_key_.find(lookup);
    if (it != index_by_key_.end()) {
      auto& e = entries_[it->second];
      if (e.count < UINT32_MAX) ++e.count;
      if (frame_seq > 0u && (e.first_frame == 0u || frame_seq < e.first_frame)) e.first_frame = frame_seq;
      if (frame_seq >= e.last_frame) e.last_frame = frame_seq;
      if (car_id != 0) e.car_id = car_id;
      if (world_pos) {
        e.world_pos[0] = world_pos[0];
        e.world_pos[1] = world_pos[1];
        e.world_pos[2] = world_pos[2];
      }
      if (!detail.empty() && e.detail[0] == '\0') copy_cstr(e.detail, sizeof(e.detail), detail);
      dirty_[it->second] = 1u;
      return;
    }
    if (entries_.size() >= kMaxUniqueEntries) {
      dropped_overflow_.fetch_add(1u, std::memory_order_relaxed);
      return;
    }
    SessionLedgerEntry e{};
    e.category = category;
    e.count = 1u;
    e.first_frame = frame_seq;
    e.last_frame = frame_seq;
    e.car_id = car_id;
    if (world_pos) {
      e.world_pos[0] = world_pos[0];
      e.world_pos[1] = world_pos[1];
      e.world_pos[2] = world_pos[2];
    }
    copy_cstr(e.key, sizeof(e.key), eff_key);
    copy_cstr(e.detail, sizeof(e.detail), detail);
    const size_t idx = entries_.size();
    entries_.push_back(e);
    dirty_.push_back(1u);
    index_by_key_.emplace(lookup, idx);
  }

  std::atomic<bool> enabled_{false};
  std::atomic<uint64_t> dropped_overflow_{0u};
  mutable std::mutex mu_;
  std::vector<SessionLedgerEntry> entries_;
  std::vector<uint8_t> dirty_;
  std::unordered_map<std::string, size_t> index_by_key_;
  uint64_t ctx_frame_seq_ = 0u;
  int32_t ctx_car_id_ = 0;
  std::array<float, 3> ctx_world_pos_{};
};

inline SessionLedger& render_session_ledger() {
  static SessionLedger ledger;
  return ledger;
}

inline SessionLedger& audio_session_ledger() {
  static SessionLedger ledger;
  return ledger;
}

}  // namespace shift::core
