#include "cutscene/vfs_cutscene_loader.h"

#include <cstdint>
#include <vector>

#include "shift/vfs/vfs.h"

namespace cutscene {
namespace {

bool read_member_text(const shift::vfs::VirtualFileSystem& vfs, std::string_view member, std::string& out_text,
                      std::string* error) {
  std::vector<uint8_t> bytes;
  const std::string direct = "media/gamemodes/" + std::string(member);
  if (vfs.read_file(direct, bytes, nullptr) && !bytes.empty()) {
    out_text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
  }
  if (vfs.read_file(member, bytes, nullptr) && !bytes.empty()) {
    out_text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
  }
  std::string zerr;
  shift::vfs::StreamingZipArchive zip;
  if (zip.open(vfs, "media/gamemodes.zip", &zerr) && zip.read_member(member, bytes, &zerr) && !bytes.empty()) {
    out_text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
  }
  if (error) *error = "cutscene member not found in VFS: " + std::string(member);
  return false;
}

}  // namespace

std::string freeroam_cutscenes_member(std::string_view world_key) {
  return std::string(world_key) + "/Cutscenes/cutscenes_default_freeroam.xml";
}

std::string race_cutscenes_member(std::string_view world_key) {
  return std::string(world_key) + "/Cutscenes/cutscenes_default_race.xml";
}

std::string track_cutscenes_member_for_world(std::string_view world_key, std::string_view dev_name) {
  return std::string(world_key) + "/Cutscenes/Tracks/cutscenes_" + std::string(dev_name) + ".xml";
}

bool load_cutscene_member_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view member, Library& out,
                                   std::string* error) {
  std::string text;
  if (!read_member_text(vfs, member, text, error)) return false;
  Library more;
  if (!parse_cutscenes(text, more, error)) return false;
  for (auto& c : more.cutscenes) out.cutscenes.push_back(std::move(c));
  return true;
}

bool load_freeroam_cutscenes_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_key,
                                      Library& out, std::string* error) {
  out.cutscenes.clear();
  if (!world_key.empty() && load_cutscene_member_from_vfs(vfs, freeroam_cutscenes_member(world_key), out, error)) {
    return true;
  }
  return load_cutscene_member_from_vfs(vfs, "Cutscenes/cutscenes_default_freeroam.xml", out, error);
}

bool load_race_cutscenes_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_key,
                                  std::string_view dev_name, Library& out, std::string* error) {
  out.cutscenes.clear();
  const bool ok =
      (!world_key.empty() && load_cutscene_member_from_vfs(vfs, race_cutscenes_member(world_key), out, error)) ||
      load_cutscene_member_from_vfs(vfs, "Cutscenes/cutscenes_default_race.xml", out, error);
  if (ok && !world_key.empty() && !dev_name.empty()) {
    std::string ignored;
    (void)load_cutscene_member_from_vfs(vfs, track_cutscenes_member_for_world(world_key, dev_name), out, &ignored);
  }
  return ok;
}

}  // namespace cutscene
