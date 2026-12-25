// Asynchronous off-thread guest car clone uploader for SceneHost.
#include "render/scene_host_guest_cloner.h"

#include <cmath>
#include <utility>

#include "render/scene_host.h"
#include "shift/core/string_utils.h"
#include "showroom.h"
#include "titles/shared/vfs_carbin_bake.h"

namespace carview {

cars::bake::Bake make_bootstrap_placeholder_car() {
  cars::bake::Bake b{};
  b.kind = cars::bake::Kind::kCar;
  b.car.media_name = "__scene_host_bootstrap__";
  b.car.display_name = "Bootstrap";
  cars::bake::Colour col{};
  col.id = 1;
  col.sequence = 1;
  col.rgb = 0x808080u;
  col.metallic = false;
  b.car.colours.push_back(std::move(col));
  cars::bake::Model mdl{};
  mdl.name = "bootstrap";
  mdl.role = cars::bake::Role::kExterior;
  cars::bake::Part part{};
  part.name = "body";
  part.bounds = {0.0f, 0.5f, 0.0f, -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f};
  part.lod_vertices.reserve(25);
  part.lod_vertices.push_back({{0.0f, 0.1f, 0.0f}, {0, 0, 0, 32767}, {32767, 32767}, {0, 0}, {255, 255, 255, 0}});
  for (int i = 0; i < 24; ++i) {
    const float a = float(i) * (6.2831853f / 24.0f);
    part.lod_vertices.push_back(
        {{std::cos(a) * 0.1f, 0.0f, std::sin(a) * 0.1f}, {0, 0, 0, 32767}, {0, 0}, {0, 0}, {255, 255, 255, 0}});
  }
  cars::bake::Subsection sub{};
  sub.technique = "body";
  sub.material = cars::bake::MaterialClass::kPaint;
  sub.lod = 1;
  sub.uv_transform = {0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f};
  sub.indices = {0u, 1u, 2u};
  part.subsections.push_back(std::move(sub));
  mdl.parts.push_back(std::move(part));
  b.models.push_back(std::move(mdl));
  return b;
}

AsyncGuestCloner::~AsyncGuestCloner() {
  stop();
}

void AsyncGuestCloner::enqueue(GuestCloneRequest req) {
  if (!req.renderer || !req.bakes) return;
  std::lock_guard<std::mutex> lk(mu_);
  stopping_ = false;
  if (!worker_.joinable()) {
    worker_ = std::thread([this]() { worker_loop(); });
  }
  queue_.push_back(QueuedJob{epoch_, std::move(req)});
  cv_.notify_one();
}

bool AsyncGuestCloner::try_pop_ready(ReadyGuestClone& out) {
  std::lock_guard<std::mutex> lk(mu_);
  while (!ready_.empty()) {
    QueuedReady q = std::move(ready_.front());
    ready_.pop_front();
    if (q.epoch != epoch_) {
      if (q.item.guest) q.item.guest->skip_wait_idle_on_destroy();
      continue;
    }
    out = std::move(q.item);
    return true;
  }
  return false;
}

void AsyncGuestCloner::stop() {
  std::thread to_join;
  std::deque<QueuedReady> dropped;
  {
    std::lock_guard<std::mutex> lk(mu_);
    stopping_ = true;
    ++epoch_;
    queue_.clear();
    dropped.swap(ready_);
    to_join = std::move(worker_);
  }
  cv_.notify_all();
  if (to_join.joinable()) to_join.join();
  {
    std::lock_guard<std::mutex> lk(mu_);
    while (!ready_.empty()) {
      dropped.push_back(std::move(ready_.front()));
      ready_.pop_front();
    }
  }
  for (auto& d : dropped) {
    if (d.item.guest) d.item.guest->skip_wait_idle_on_destroy();
  }
}

std::unique_ptr<Showroom> build_guest_car_sync(const GuestCloneRequest& req) {
  if (!req.renderer || !req.bakes) return nullptr;
  auto gs = std::make_unique<Showroom>(*req.renderer);
  gs->set_guest();
  ShowroomOptions opt{};
  const auto& g = req.renderer->graphics_settings();
  const bool host_max_lod = req.host && req.host->showroom() && req.host->showroom()->force_max_lod();
  opt.prefer_lod1 = !host_max_lod && !g.max_lod && g.model_lod < modern::LodQuality::kUltra;
  opt.game_root = req.game_root;
  opt.visual.show_roll_cage = (req.upgrade_flags & 1u) != 0u;
  const VfsCarPaintScope paint_scope(opt, req.host, req.asset_index);
  std::string err;
  const auto& b = *req.bakes;
  if (!gs->load_from_bakes(b.car, b.wheel, b.tyre, b.tyre_textures, b.shared, opt, err) || !gs->upload(err)) {
    gs->skip_wait_idle_on_destroy();
    return nullptr;
  }
  if (!req.media_name.empty()) {
    std::string lamp_car = req.media_name;
    if (shift::core::iends_with_ascii(lamp_car, "_slod") && lamp_car.size() > 5u) {
      lamp_car.resize(lamp_car.size() - 5u);
    }
    if (req.vfs) {
      gs->load_car_lamps_from_vfs(*req.vfs, lamp_car);
    }
#ifndef SHIFT_FORZATECH_RENDER_EXPORTS
    else if (!opt.game_root.empty()) {
      gs->load_car_lamps(opt.game_root, lamp_car);
    }
#endif
  }
  if (req.has_custom_livery && !req.custom_livery_rgba.empty()) {
    std::string lerr;
    (void)gs->set_custom_livery(req.custom_livery_rgba.data(), req.custom_livery_w, req.custom_livery_h, lerr,
                                req.custom_livery_fmt, req.custom_livery_rgba.size());
  }
  return gs;
}

void AsyncGuestCloner::worker_loop() {
  while (true) {
    QueuedJob job{};
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [this]() { return stopping_ || !queue_.empty(); });
      if (stopping_) return;
      job = std::move(queue_.front());
      queue_.pop_front();
    }
    auto gs = build_guest_car_sync(job.req);
    std::lock_guard<std::mutex> lk(mu_);
    if (!stopping_ && job.epoch == epoch_) {
      ready_.push_back(QueuedReady{job.epoch, ReadyGuestClone{job.req.asset_index, std::move(gs)}});
    } else if (gs) {
      gs->skip_wait_idle_on_destroy();
    }
  }
}

}  // namespace carview
