#include "runtime/vfs_workshop_context.h"

#include <cstdio>
#include <vector>

#include "shift/catalog/string_table_resolver.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

bool read_vfs_text_member(const shift::vfs::VirtualFileSystem& vfs, std::string_view archive, std::string_view member,
                          std::string& out) {
  std::vector<uint8_t> bytes;
  if (!vfs.read_nested_member(archive, member, bytes, nullptr) || bytes.empty()) return false;
  out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  return true;
}

bool read_gamedb_bytes(const shift::vfs::VirtualFileSystem& vfs, std::vector<uint8_t>& out) {
  static constexpr const char* kDirectPaths[] = {
      "media/db/gamedb.slt",
      "media/db/gamedb_tu.slt",
      "db/gamedb.slt",
  };
  for (const char* p : kDirectPaths) {
    if (vfs.read_file(p, out, nullptr) && !out.empty()) return true;
  }
  static constexpr const char* kArchives[] = {"media/db.zip", "media/media.zip"};
  static constexpr const char* kMembers[] = {"gamedb.slt", "db/gamedb.slt"};
  for (const char* arch : kArchives) {
    for (const char* mem : kMembers) {
      if (vfs.read_nested_member(arch, mem, out, nullptr) && !out.empty()) return true;
    }
  }
  return false;
}

}  // namespace

void VfsWorkshopContext::reset() {
  attempted_ = false;
  game_id_.clear();
  db_.reset();
  phys_settings_ = {};
  has_phys_settings_ = false;
  pi_cfg_ = {};
  bands_.clear();
  special_colors_.clear();
  wheels_.clear();
}

bool VfsWorkshopContext::ensure(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id) {
  if (attempted_ && game_id_ == game_id) return ready();
  reset();
  attempted_ = true;
  game_id_ = std::string(game_id);

  std::vector<uint8_t> db_bytes;
  if (!read_gamedb_bytes(vfs, db_bytes)) return false;

  auto db = std::make_unique<cars::PartsDb>();
  std::string err;
  if (!db->open_sqlite_bytes(db_bytes, &err)) {
    std::fprintf(stderr, "[%s] workshop-ctx: PartsDb open failed: %s\n", game_id_.c_str(), err.c_str());
    return false;
  }

  std::string ps_text;
  if (read_vfs_text_member(vfs, "media/physics.zip", "PhysicsSettings.ini", ps_text) ||
      read_vfs_text_member(vfs, "media/physics.zip", "physicssettings.ini", ps_text)) {
    has_phys_settings_ = cars::parse_physics_settings(ps_text, phys_settings_, nullptr);
  }

  std::string pi_text;
  bool has_pi = false;
  if (read_vfs_text_member(vfs, "media/physics.zip", "PI.xml", pi_text) ||
      read_vfs_text_member(vfs, "media/physics.zip", "pi.xml", pi_text)) {
    has_pi = garage::parse_pi_xml(pi_text, pi_cfg_, nullptr);
  }
  if (!has_pi) pi_cfg_ = garage::synthetic_pi_config();

  (void)garage::load_class_bands(*db, bands_, nullptr);
  (void)cars::query_special_colors(*db, special_colors_, nullptr);
  (void)cars::query_aftermarket_wheels(*db, wheels_, nullptr);
  db_ = std::move(db);
  return true;
}

bool VfsWorkshopContext::build_fitted_params(const garage::Car& gcar, drive::CarParams& out_params,
                                             cars::CarPhysics* out_phys) const {
  if (!ready() || gcar.car_id <= 0) return false;
  cars::CarPhysics phys{};
  std::string err;
  if (!db_->physics(gcar.car_id, garage::fitted(gcar), phys, &err)) return false;
  drive::geometry_from_physics(phys, out_params);
  drive::apply_physics(phys, phys_settings_, out_params);
  if (out_phys) *out_phys = std::move(phys);
  return true;
}

bool VfsWorkshopContext::evaluate_pi_and_stats(const garage::Car& gcar, garage::PiResult& out_pi,
                                               garage::CarStats* out_stats) const {
  if (!ready() || gcar.car_id <= 0) return false;
  if (!garage::compute_pi_for_car(*db_, gcar.car_id, garage::fitted(gcar), phys_settings_, pi_cfg_, bands_, out_pi)) {
    return false;
  }
  if (out_stats) *out_stats = out_pi.stats;
  return true;
}

bool VfsWorkshopContext::resolve_visual(const garage::Car& gcar, cars::VisualSetup& out) const {
  if (!ready() || gcar.car_id <= 0) return false;
  std::string err;
  return cars::resolve_visual_setup(*db_, gcar.car_id, garage::fitted(gcar), out, &err);
}

garage::AutoUpgradePlan VfsWorkshopContext::plan_auto_upgrade(const garage::Garage& g, int64_t garage_id,
                                                              int target_class, int discount_percent) const {
  if (!ready()) return {};
  return garage::plan_auto_upgrade(g, *db_, garage_id, target_class, discount_percent, phys_settings_, pi_cfg_, bands_);
}

std::string VfsWorkshopContext::resolve_label(const shift::catalog::StringTableResolver* loc, std::string_view raw,
                                              std::string_view fallback) {
  if (loc && !raw.empty()) {
    if (auto resolved = loc->resolve(raw); resolved && !resolved->empty()) return *resolved;
  }
  if (!raw.empty() && !shift::catalog::StringTableResolver::is_unresolved_key(raw)) return std::string(raw);
  return std::string(fallback);
}

}  // namespace carview
