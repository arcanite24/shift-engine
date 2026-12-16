#include "renderer_internal.h"

#include <atomic>
#include <mutex>
#include <unordered_map>

namespace carview {
namespace {

std::atomic<uint32_t> g_borrowed_hook_count{0};
std::mutex g_borrowed_hook_mutex;
std::unordered_map<const Renderer*, BorrowedQueueHooks> g_borrowed_hooks;

}  // namespace

void set_borrowed_queue_hooks(const Renderer* r, const BorrowedQueueHooks* hooks) {
  if (!r) return;
  std::lock_guard<std::mutex> lock(g_borrowed_hook_mutex);
  if (hooks && (hooks->lock || hooks->unlock)) {
    const bool inserted = g_borrowed_hooks.find(r) == g_borrowed_hooks.end();
    g_borrowed_hooks[r] = *hooks;
    if (inserted) g_borrowed_hook_count.fetch_add(1u, std::memory_order_release);
  } else {
    if (g_borrowed_hooks.erase(r) > 0u) {
      g_borrowed_hook_count.fetch_sub(1u, std::memory_order_release);
    }
  }
}

BorrowedQueueHooks get_borrowed_queue_hooks(const Renderer* r) {
  if (!r || g_borrowed_hook_count.load(std::memory_order_acquire) == 0u) return {};
  std::lock_guard<std::mutex> lock(g_borrowed_hook_mutex);
  const auto it = g_borrowed_hooks.find(r);
  return it != g_borrowed_hooks.end() ? it->second : BorrowedQueueHooks{};
}

}  // namespace carview
