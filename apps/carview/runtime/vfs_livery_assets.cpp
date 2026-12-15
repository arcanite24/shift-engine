#include "runtime/vfs_livery_assets.h"

#include <stb_image.h>
#include <algorithm>
#include <cmath>

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

using shift::core::lower_ascii;

void rasterize_vinyl_mesh_into_rgba(const cars::VinylMesh& mesh, const cars::VinylLayer& layer,
                                    const cars::LiveryPlaneRect& prect, const cars::LiveryPlaneMask* mask,
                                    std::vector<uint8_t>& rgba, uint32_t size) {
  if (mesh.vertices.empty() || mesh.indices.size() < 3u || size == 0u) return;
  const float span_x = std::max(1e-4f, mesh.max_x - mesh.min_x);
  const float span_y = std::max(1e-4f, mesh.max_y - mesh.min_y);
  const float mid_x = 0.5f * (mesh.min_x + mesh.max_x);
  const float mid_y = 0.5f * (mesh.min_y + mesh.max_y);
  const float rad = (layer.rot_deg + prect.rot_deg) * (3.14159265f / 180.0f);
  const float cs = std::cos(rad), sn = std::sin(rad);
  const float cx = (prect.u0 + layer.x * prect.w) * float(size);
  const float cy = (prect.v0 + layer.y * prect.h) * float(size);
  const float sx = layer.scale_x * prect.w * prect.x_scale * float(size) * (layer.flip_x ? -1.0f : 1.0f);
  const float sy = layer.scale_y * prect.h * prect.y_scale * float(size) * (layer.flip_y ? -1.0f : 1.0f);
  const float lr = float((layer.rgb >> 16) & 0xFFu);
  const float lg = float((layer.rgb >> 8) & 0xFFu);
  const float lb = float(layer.rgb & 0xFFu);
  const float la = std::clamp(layer.alpha, 0.0f, 1.0f);

  auto xform = [&](const cars::VinylVertex& v) -> std::array<float, 2> {
    const float nx = (v.x - mid_x) / span_x;
    const float ny = (v.y - mid_y) / span_y;
    const float rx = (nx + ny * layer.skew) * sx;
    const float ry = ny * sy;
    return {cx + rx * cs - ry * sn, cy + rx * sn + ry * cs};
  };

  for (size_t i = 0; i + 2u < mesh.indices.size(); i += 3u) {
    const uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1u], i2 = mesh.indices[i + 2u];
    if (i0 >= mesh.vertices.size() || i1 >= mesh.vertices.size() || i2 >= mesh.vertices.size()) continue;
    const auto p0 = xform(mesh.vertices[i0]);
    const auto p1 = xform(mesh.vertices[i1]);
    const auto p2 = xform(mesh.vertices[i2]);
    const float area = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p2[0] - p0[0]) * (p1[1] - p0[1]);
    if (std::fabs(area) < 1e-4f) continue;

    const int min_px = std::clamp(int(std::floor(std::min({p0[0], p1[0], p2[0]}))), 0, int(size) - 1);
    const int max_px = std::clamp(int(std::ceil(std::max({p0[0], p1[0], p2[0]}))), 0, int(size) - 1);
    const int min_py = std::clamp(int(std::floor(std::min({p0[1], p1[1], p2[1]}))), 0, int(size) - 1);
    const int max_py = std::clamp(int(std::ceil(std::max({p0[1], p1[1], p2[1]}))), 0, int(size) - 1);
    const float inv_area = 1.0f / area;

    const uint32_t vc = mesh.vertices[i0].argb;
    const float sr = mesh.is_decal ? float((vc >> 16) & 0xFFu) : lr;
    const float sg = mesh.is_decal ? float((vc >> 8) & 0xFFu) : lg;
    const float sb = mesh.is_decal ? float(vc & 0xFFu) : lb;
    const float sa = mesh.is_decal ? (float((vc >> 24) & 0xFFu) / 255.0f) * la : la;
    if (sa <= 1e-3f) continue;

    for (int py = min_py; py <= max_py; ++py) {
      for (int px = min_px; px <= max_px; ++px) {
        const float fx = float(px) + 0.5f, fy = float(py) + 0.5f;
        const float w0 = ((p1[0] - fx) * (p2[1] - fy) - (p2[0] - fx) * (p1[1] - fy)) * inv_area;
        const float w1 = ((p2[0] - fx) * (p0[1] - fy) - (p0[0] - fx) * (p2[1] - fy)) * inv_area;
        const float w2 = 1.0f - w0 - w1;
        if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

        float eff_a = sa;
        if (mask && mask->width > 0u && mask->height > 0u && !mask->alpha.empty()) {
          const uint32_t mx = std::min(mask->width - 1u, uint32_t((float(px) / float(size)) * float(mask->width)));
          const uint32_t my = std::min(mask->height - 1u, uint32_t((float(py) / float(size)) * float(mask->height)));
          eff_a *= float(mask->alpha[size_t(my) * mask->width + mx]) / 255.0f;
          if (eff_a <= 1e-3f) continue;
        }
        uint8_t* dst = &rgba[(size_t(py) * size + size_t(px)) * 4u];
        if (layer.is_mask) {
          dst[3] = uint8_t(float(dst[3]) * (1.0f - eff_a));
        } else {
          const float da = float(dst[3]) / 255.0f;
          const float out_a = eff_a + da * (1.0f - eff_a);
          if (out_a > 1e-4f) {
            dst[0] = uint8_t(std::clamp((sr * eff_a + float(dst[0]) * da * (1.0f - eff_a)) / out_a, 0.0f, 255.0f));
            dst[1] = uint8_t(std::clamp((sg * eff_a + float(dst[1]) * da * (1.0f - eff_a)) / out_a, 0.0f, 255.0f));
            dst[2] = uint8_t(std::clamp((sb * eff_a + float(dst[2]) * da * (1.0f - eff_a)) / out_a, 0.0f, 255.0f));
            dst[3] = uint8_t(std::clamp(out_a * 255.0f, 0.0f, 255.0f));
          }
        }
      }
    }
  }
}

}  // namespace

bool VfsLiveryAssets::open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string* error) {
  vinyls_.clear();
  decals_.clear();
  cache_.clear();
  archive_vpath_.clear();

  static constexpr const char* kCandidates[] = {"media/livery.zip", "media/Livery.zip", "livery.zip"};
  shift::vfs::StreamingZipArchive zip;
  for (const char* cand : kCandidates) {
    if (zip.open(vfs, cand, nullptr)) {
      archive_vpath_ = cand;
      break;
    }
  }
  if (archive_vpath_.empty()) {
    if (error) *error = "Livery.zip not found in VFS";
    return false;
  }
  for (const std::string& mem : zip.list_members_with_suffix(".carbin")) {
    const std::string lo = lower_ascii(mem);
    if (lo.find("decal") != std::string::npos) {
      decals_.push_back(mem);
    } else {
      vinyls_.push_back(mem);
    }
  }
  std::sort(vinyls_.begin(), vinyls_.end());
  std::sort(decals_.begin(), decals_.end());
  return !vinyls_.empty() || !decals_.empty();
}

const cars::VinylMesh* VfsLiveryAssets::load_shape(const shift::vfs::VirtualFileSystem& vfs,
                                                   const std::string& member_path, std::string* error) {
  if (member_path.empty() || archive_vpath_.empty()) return nullptr;
  if (const auto it = cache_.find(member_path); it != cache_.end()) return &it->second;
  std::vector<uint8_t> bytes;
  if (!vfs.read_nested_member(archive_vpath_, member_path, bytes, error) || bytes.empty()) return nullptr;
  cars::VinylMesh mesh{};
  if (!cars::parse_vinyl_carbin(bytes, mesh, error)) return nullptr;
  mesh.name = member_path;
  auto [it, _] = cache_.emplace(member_path, std::move(mesh));
  return &it->second;
}

bool VfsLiveryAssets::load_car_masks_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view car_media,
                                              cars::LiveryMaskSet& out, std::string* error) {
  out.planes.clear();
  if (car_media.empty()) return false;
  const std::string zip_vpath = "media/cars/" + lower_ascii(car_media) + ".zip";
  shift::vfs::StreamingZipArchive zip;
  if (!zip.open(vfs, zip_vpath, error)) return false;

  static constexpr const char* kPlanes[] = {"top", "left", "right", "front", "back", "wing"};
  for (const char* pname : kPlanes) {
    std::string member;
    for (const std::string& m : zip.list_members_with_suffix(".tga")) {
      const std::string lo = lower_ascii(m);
      if (lo.find("liverymasks") != std::string::npos && lo.find(pname) != std::string::npos) {
        member = m;
        break;
      }
    }
    if (member.empty()) continue;
    std::vector<uint8_t> raw;
    if (!zip.read_member(member, raw, nullptr) || raw.empty()) continue;
    int w = 0, h = 0, ch = 0;
    unsigned char* img = stbi_load_from_memory(raw.data(), int(raw.size()), &w, &h, &ch, 4);
    if (!img || w <= 0 || h <= 0) {
      if (img) stbi_image_free(img);
      continue;
    }
    cars::LiveryPlaneMask pm{};
    pm.plane_name = pname;
    pm.width = uint32_t(w);
    pm.height = uint32_t(h);
    pm.alpha.resize(size_t(w) * size_t(h));
    for (size_t i = 0; i < pm.alpha.size(); ++i) pm.alpha[i] = img[i * 4u + 3u];
    stbi_image_free(img);
    out.planes.push_back(std::move(pm));
  }
  return !out.planes.empty();
}

bool VfsLiveryAssets::composite(const shift::vfs::VirtualFileSystem& vfs, const cars::LiveryDocument& doc,
                                const std::vector<cars::bake::LiveryPlane>* planes, const cars::LiveryMaskSet* masks,
                                std::vector<uint8_t>& out_rgba, uint32_t size) {
  if (size == 0u) return false;
  cars::LiveryDocument builtin_only = doc;
  builtin_only.layers.clear();
  for (const auto& l : doc.layers) {
    if (l.visible && (l.shape_path.empty() || l.shape_path[0] == '@')) builtin_only.layers.push_back(l);
  }
  if (!cars::composite_livery(builtin_only, nullptr, planes, out_rgba, size, masks)) {
    out_rgba.assign(size_t(size) * size_t(size) * 4u, 0u);
  }
  for (const auto& l : doc.layers) {
    if (!l.visible || l.shape_path.empty() || l.shape_path[0] == '@') continue;
    const cars::VinylMesh* mesh = load_shape(vfs, l.shape_path, nullptr);
    if (!mesh) continue;
    const cars::LiveryPlaneRect prect = cars::resolve_livery_plane_rect(planes, l.plane);
    const cars::LiveryPlaneMask* mask = masks ? masks->find_plane(l.plane) : nullptr;
    rasterize_vinyl_mesh_into_rgba(*mesh, l, prect, mask, out_rgba, size);
  }
  return true;
}

}  // namespace carview
