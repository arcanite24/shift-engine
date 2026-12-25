// Structural unit tests & negative controls for Native ForzaTech parity manifest & depth export.
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "forzatech_parity_format.h"

namespace {

using namespace shift::forzatech_render;

int fail(const char* msg) {
  std::cerr << "FAIL: " << msg << "\n";
  return 1;
}

int test_depth_linearization() {
  // Reverse-Z: raw=1.0 -> near_plane, raw=0.0 -> far_plane.
  const float near_m = 0.25f, far_m = 20000.0f;
  const float d_near = linearize_depth_meters(1.0f, near_m, far_m, true);
  const float d_far = linearize_depth_meters(0.0f, near_m, far_m, true);
  if (std::fabs(d_near - near_m) > 1e-4f) return fail("reverse-Z near depth mismatch");
  if (std::fabs(d_far - far_m) > 1e-1f) return fail("reverse-Z far depth mismatch");

  // Exact analytic midpoint: for depth D=100 m in reverse-Z, raw z = (n*(f - D)) / (D*(f - n)).
  const float target_d = 100.0f;
  const float raw_z = (near_m * (far_m - target_d)) / (target_d * (far_m - near_m));
  const float recovered = linearize_depth_meters(raw_z, near_m, far_m, true);
  if (std::fabs(recovered - target_d) > 1e-3f) return fail("reverse-Z 100m round-trip mismatch");

  // Standard-Z: raw=0.0 -> near_plane, raw=1.0 -> far_plane.
  if (std::fabs(linearize_depth_meters(0.0f, near_m, far_m, false) - near_m) > 1e-4f)
    return fail("standard-Z near mismatch");
  if (std::fabs(linearize_depth_meters(1.0f, near_m, far_m, false) - far_m) > 1e-1f)
    return fail("standard-Z far mismatch");
  return 0;
}

int test_strict_retail_audit_and_negative_controls() {
  ParityManifestInput clean{};
  clean.world_name = "colorado";
  clean.device_name = "TestVulkanGPU";
  clean.render_w = 1280u;
  clean.render_h = 720u;
  clean.output_w = 1280u;
  clean.output_h = 720u;
  clean.msaa = 4u;
  clean.quality_preset = 4u;
  clean.emissive_switch[0] = -0.75f;
  clean.emissive_switch[1] = 1.0f;
  clean.sun_dir[0] = 0.575f;
  clean.sun_dir[1] = 0.805f;
  clean.sun_dir[2] = 0.149f;
  clean.cars.push_back(ParityCarEntry{42u, 1001, {1.0f, 2.0f, 3.0f}, 25.5f, true});

  std::vector<std::string> violations;
  if (!is_strict_retail_clean(clean, violations) || !violations.empty())
    return fail("clean retail manifest flagged violations");

  const std::string json = format_native_manifest_json(clean);
  if (json.find("\"schema\": \"pinyon-shift.native-frame-manifest.v1\"") == std::string::npos)
    return fail("manifest missing schema");
  if (json.find("\"strict_clean\": true") == std::string::npos) return fail("manifest missing strict_clean=true");
  if (json.find("\"auth_lighting_active\": true") == std::string::npos)
    return fail("manifest missing auth_lighting_active=true");
  if (json.find("\"placeholder_white_draws\": 0") == std::string::npos)
    return fail("manifest missing zero fallback counter");

  // Negative Control 1: Enable VRS + SSAO -> strict_retail_clean MUST fail and name both.
  ParityManifestInput dirty = clean;
  dirty.vrs_active = true;
  dirty.ssao_active = true;
  if (is_strict_retail_clean(dirty, violations)) return fail("NEGATIVE CONTROL FAIL: VRS+SSAO passed strict audit");
  if (violations.size() != 2u) return fail("NEGATIVE CONTROL FAIL: expected exactly 2 strict violations");
  const std::string dirty_json = format_native_manifest_json(dirty);
  if (dirty_json.find("\"strict_clean\": false") == std::string::npos ||
      dirty_json.find("vrs_active=true") == std::string::npos)
    return fail("NEGATIVE CONTROL FAIL: dirty manifest did not serialize violations");

  // Negative Control 2: Non-zero placeholder_white_draws must appear explicitly in JSON.
  ParityManifestInput fb = clean;
  fb.placeholder_white_draws = 7u;
  if (format_native_manifest_json(fb).find("\"placeholder_white_draws\": 7") == std::string::npos)
    return fail("NEGATIVE CONTROL FAIL: fallback counter omitted");

  // Slice 1: Reconciled vs visible crowd telemetry & particle diagnostic counters.
  ParityManifestInput telem = clean;
  telem.crowd_spectators = 54u;
  telem.reconciled_crowd_spectators = 54u;
  telem.visible_crowd_spectators = 12u;
  telem.live_particles = 19u;
  telem.particle_unresolved_effects = 0u;
  telem.particle_rejected_count = 0u;
  const std::string tjson = format_native_manifest_json(telem);
  if (tjson.find("\"reconciled_crowd_spectators\": 54") == std::string::npos)
    return fail("manifest missing reconciled_crowd_spectators");
  if (tjson.find("\"visible_crowd_spectators\": 12") == std::string::npos)
    return fail("manifest missing visible_crowd_spectators");
  if (tjson.find("\"particle_unresolved_effects\": 0") == std::string::npos)
    return fail("manifest missing particle_unresolved_effects");
  if (tjson.find("\"particle_rejected_count\": 0") == std::string::npos)
    return fail("manifest missing particle_rejected_count");

  // Negative Control 3: Unresolved particle effects / rejected particles must appear explicitly.
  ParityManifestInput pbad = telem;
  pbad.particle_unresolved_effects = 3u;
  pbad.particle_rejected_count = 11u;
  const std::string pbad_json = format_native_manifest_json(pbad);
  if (pbad_json.find("\"particle_unresolved_effects\": 3") == std::string::npos ||
      pbad_json.find("\"particle_rejected_count\": 11") == std::string::npos)
    return fail("NEGATIVE CONTROL FAIL: particle diagnostic counters omitted");

  return 0;
}

}  // namespace

int main() {
  if (int r = test_depth_linearization()) return r;
  if (int r = test_strict_retail_audit_and_negative_controls()) return r;
  std::cout << "parity_dump_manifest_tests: ALL PASSED\n";
  return 0;
}
