// Process-wide VFS audio mount bridge allowing libs/audio loaders and streaming decoders
// to read banks, FEVs, and XMLs transparently from VirtualFileSystem (XISO/TU/ZIP) or disk.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace shift::vfs {
class VirtualFileSystem;
}

namespace audio {

// RAII mount token exposing a VirtualFileSystem under a unique virtual root path ("vfs://m<id>").
class ScopedVfsAudioMount {
 public:
  ScopedVfsAudioMount() = default;
  explicit ScopedVfsAudioMount(const shift::vfs::VirtualFileSystem* vfs);
  ~ScopedVfsAudioMount();

  ScopedVfsAudioMount(const ScopedVfsAudioMount&) = delete;
  ScopedVfsAudioMount& operator=(const ScopedVfsAudioMount&) = delete;
  ScopedVfsAudioMount(ScopedVfsAudioMount&& other) noexcept;
  ScopedVfsAudioMount& operator=(ScopedVfsAudioMount&& other) noexcept;

  void reset(const shift::vfs::VirtualFileSystem* vfs = nullptr);
  bool valid() const { return id_ != 0u; }
  const std::filesystem::path& root() const { return root_; }

 private:
  uint64_t id_ = 0u;
  std::filesystem::path root_;
};

// Returns true when `path` refers to a registered "vfs://m<id>/..." virtual mount.
bool is_vfs_audio_path(const std::filesystem::path& path);

// Resolves a "vfs://m<id>/<rel>" path to its mounted VirtualFileSystem and normalized relative vpath.
const shift::vfs::VirtualFileSystem* resolve_vfs_audio_path(const std::filesystem::path& path, std::string& out_vpath);

// Dual-mode I/O helpers: route "vfs://..." paths to VirtualFileSystem, all other paths to host FS.
bool io_exists(const std::filesystem::path& path);
bool io_file_size(const std::filesystem::path& path, uint64_t& out_size);
bool io_read_bytes(const std::filesystem::path& path, std::vector<uint8_t>& out);
std::string io_read_text(const std::filesystem::path& path);
bool io_read_range(const std::filesystem::path& path, uint64_t offset, uint32_t bytes, std::vector<uint8_t>& out);
std::vector<std::string> io_list_files(const std::filesystem::path& root, std::string_view prefix);
std::vector<std::filesystem::path> io_list_dir(const std::filesystem::path& dir);

}  // namespace audio
