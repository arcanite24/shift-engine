// Wave 3 regression tests + negative controls:
// - FM3 & FH2 cockpit ShaderSettings.xml / Normal.xml overrides (cockpit_metal, cockpit_headliner, plastic2)
// - FM3 RMB vertex layouts (BARR_, RDLINE_, RDDET_, CHAIN_, FLARE_, etc.) & SHLDR_4CLR_BLND_MASK_2 opaque blend
// - VFS multi-format image decoding (XDS/DDS/TGA), FM3 scalar particle <Size value="..."/>, Driver.zip normal-map guard
// - Live mounted corpus (--corpus): FH2 ISO+TU2 & FM3 Disc 1 100% VFS particle/spectator/pgeo/treadmark/driver loading
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "cars/bake.h"
#include "cars/shader_settings.h"
#include "fh1data/rmb.h"
#include "fm3_material_resolve.h"
#include "render/showroom_rival_drivers.h"
#include "shift/vfs/vfs.h"
#include "world/vfx.h"
#include "world/vfx_vfs_loader.h"
#include "world/world.h"
#include "world/world_anim.h"
#include "world/world_anim_vfs_loader.h"

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

bool near_f(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

void test_cockpit_shader_settings() {
  // 1. AUD_R8Plus_13 overrides (cockpit_metal = 0.348, cockpit_headliner = 0.15, cockpit_plastic = 0.10).
  const char* r8_xml = R"(
    <ShaderSettings>
      <cockpit_headliner><CockpitHeadlinerColor r="0.150000" g="0.150000" b="0.150000" a="0.0"/></cockpit_headliner>
      <cockpit_metal><PaintScale value="0.348000"/></cockpit_metal>
      <cockpit_plastic><CockpitPlasticPaintScale value="0.100000"/></cockpit_plastic>
    </ShaderSettings>
  )";
  cars::CarShaderOverrides r8{};
  expect(cars::parse_car_shader_settings_xml(r8_xml, r8), "R8 ShaderSettings.xml parsed");
  expect(r8.has_cockpit_metal_scale && near_f(r8.cockpit_metal_scale, 0.348f), "R8 cockpit_metal PaintScale == 0.348");
  expect(r8.has_cockpit_headliner_color && near_f(r8.cockpit_headliner_color[0], 0.15f), "R8 headliner == 0.15");
  expect(r8.has_cockpit_plastic_scale && near_f(r8.cockpit_plastic_scale, 0.10f), "R8 cockpit_plastic == 0.10");

  // 2. FOR_Fiesta_09 overrides (cockpit_bump_plastic2 + cockpit_gauge_needle).
  const char* fiesta_xml = R"(
    <ShaderSettings>
      <cockpit_bump_plastic2><CockpitBumpScale value="0.30000"/></cockpit_bump_plastic2>
      <cockpit_gauge_needle><GaugeEmissiveScale value="5.000000"/></cockpit_gauge_needle>
    </ShaderSettings>
  )";
  cars::CarShaderOverrides fiesta{};
  expect(cars::parse_car_shader_settings_xml(fiesta_xml, fiesta), "Fiesta ShaderSettings.xml parsed");
  expect(near_f(fiesta.cockpit_bump_plastic_normal_scale, 0.30f), "Fiesta cockpit_bump_plastic2 bump scale == 0.30");
  expect(fiesta.has_gauge_emissive_override && near_f(fiesta.gauge_emissive_scale, 5.0f), "Fiesta gauge scale == 5.0");

  // 3. FM3 Normal.xml vs FH2 Normal.xml defaults (cockpit_metal & plastic2).
  const char* fm3_normal = R"(
    <ShaderSettings>
      <cockpit_metal><MinShadowValue value="0.25"/></cockpit_metal>
      <cockpit_headliner><CockpitHeadlinerColor r="0.24" g="0.24" b="0.24"/></cockpit_headliner>
      <plastic2><PaintScale value="0.150000"/></plastic2>
    </ShaderSettings>
  )";
  cars::ShaderSettingsSet fm3_set{};
  expect(cars::parse_normal_cockpit_settings_xml(fm3_normal, fm3_set), "FM3 Normal.xml cockpit parsed");
  expect(fm3_set.has_cockpit_metal_scale && near_f(fm3_set.cockpit_metal_scale, 1.0f), "FM3 cockpit_metal == 1.0");
  expect(fm3_set.has_plastic2_paint_scale && near_f(fm3_set.plastic2_paint_scale, 0.15f), "FM3 plastic2 == 0.15");
  expect(near_f(fm3_set.cockpit_headliner_color[0], 0.24f), "FM3 headliner == 0.24");

  const char* fh2_normal = R"(
    <ShaderSettings>
      <cockpit_metal><PaintScale value="0.00200"/></cockpit_metal>
      <plastic2><PaintScale value="0.75000"/></plastic2>
    </ShaderSettings>
  )";
  cars::ShaderSettingsSet fh2_set{};
  expect(cars::parse_normal_cockpit_settings_xml(fh2_normal, fh2_set), "FH2 Normal.xml cockpit parsed");
  expect(fh2_set.has_cockpit_metal_scale && near_f(fh2_set.cockpit_metal_scale, 0.002f), "FH2 cockpit_metal == 0.002");
  expect(fh2_set.has_plastic2_paint_scale && near_f(fh2_set.plastic2_paint_scale, 0.75f), "FH2 plastic2 == 0.75");

  // NC-W3-1: empty/malformed XML must NOT set override flags.
  cars::CarShaderOverrides bad{};
  expect(!cars::parse_car_shader_settings_xml(
             "<ShaderSettings><cockpit_metal><PaintScale value=\"-1\"/></cockpit_metal></ShaderSettings>", bad),
         "NC-W3-1: negative PaintScale rejected");
  expect(!bad.has_cockpit_metal_scale, "NC-W3-1: has_cockpit_metal_scale stays false");

  // 4. Retail FH2 AUD_R8Plus_13 cockpit.carbin raw "plastic" maps to shaders_v16::cockpit_plastic/p0 (kInterior),
  // while exterior LOD0 "plastic" and "plastic2" remain kOpaque (+ negative controls).
  expect(cars::classify("plastic", false, cars::bake::Role::kCockpit) == cars::bake::MaterialClass::kInterior,
         "cockpit raw 'plastic' classifies as kInterior (binds interior_lod0.xds + CockpitPlasticPaintScale)");
  expect(cars::classify("plastic", false, cars::bake::Role::kLod0) == cars::bake::MaterialClass::kOpaque,
         "NC-W3-2: exterior LOD0 'plastic' stays kOpaque");
  expect(cars::classify("plastic2", false, cars::bake::Role::kCockpit) == cars::bake::MaterialClass::kOpaque,
         "NC-W3-3: 'plastic2' stays kOpaque (dullplastic/p0)");
}

void test_fm3_rmb_layouts_and_materials() {
  const auto l_barr_nolm = fh1::rmb_vertex_layout("UI_BARR_SHAD_DIFF_SPEC_NORM_NOLM_2", 32u);
  expect(l_barr_nolm.known && l_barr_nolm.normal == 12 && l_barr_nolm.texcoord[0] == 16 && l_barr_nolm.colour == 20 &&
             l_barr_nolm.tangent == 24,
         "UI_BARR_SHAD_DIFF_SPEC_NORM_NOLM_2 32B layout");

  const auto l_barr_lm = fh1::rmb_vertex_layout("UI_BARR_SHAD_DIFF_SPEC_NORM_2", 32u);
  expect(l_barr_lm.known && l_barr_lm.normal == 12 && l_barr_lm.texcoord[0] == 16 && l_barr_lm.texcoord[1] == 20 &&
             l_barr_lm.tangent == 24,
         "UI_BARR_SHAD_DIFF_SPEC_NORM_2 32B layout");

  // Retail ui_barr_shad_diff_spec_norm_ovrly_nolm_2.fxobj VS: TEXCOORD1@16, TEXCOORD0@20, COLOR0@24, TANGENT0@28.
  const auto l_barr_ovly = fh1::rmb_vertex_layout("UI_BARR_SHAD_DIFF_SPEC_NORM_OVRLY_NOLM_2", 36u);
  expect(l_barr_ovly.known && l_barr_ovly.texcoord[0] == 20 && l_barr_ovly.texcoord[1] == 16 &&
             l_barr_ovly.colour == 24 && l_barr_ovly.tangent == 28,
         "UI_BARR_SHAD_DIFF_SPEC_NORM_OVRLY_NOLM_2 36B layout");

  const auto l_rdline = fh1::rmb_vertex_layout("RDLINE_BLND_SPEC_OPAC_3", 24u);
  expect(l_rdline.known && l_rdline.normal == 12 && l_rdline.texcoord[0] == 16 && l_rdline.texcoord[1] == 20,
         "RDLINE_BLND_SPEC_OPAC_3 24B layout");

  const auto l_rddet = fh1::rmb_vertex_layout("RDDET_DIFF_OPAC_2", 24u);
  expect(l_rddet.known && l_rddet.normal == 12 && l_rddet.texcoord[0] == 16, "RDDET_DIFF_OPAC_2 24B layout");

  const auto l_chain = fh1::rmb_vertex_layout("CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM", 24u);
  expect(l_chain.known && l_chain.texcoord[0] == 16, "CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM 24B layout");

  const auto l_flare = fh1::rmb_vertex_layout("FLARE_DIFF_OPAC_RGBA", 24u);
  expect(l_flare.known && l_flare.colour == 12 && l_flare.texcoord[0] == 16, "FLARE_DIFF_OPAC_RGBA 24B layout");
  expect(world::effect_blend("FLARE_DIFF_OPAC_RGBA") == world::Blend::kAdditive, "FLARE_ is kAdditive");

  // NC-W3-2: Unknown effect MUST remain unknown (no silent guessing).
  const auto l_bad = fh1::rmb_vertex_layout("ZZZ_UNKNOWN_SHADER_99", 32u);
  expect(!l_bad.known && l_bad.texcoord[0] == -1, "NC-W3-2: unknown shader rejected");

  // SHLDR_4CLR_BLND_MASK_2 must stay kOpaque (never alpha cutout via _MASK!).
  world::MeshMaterial mm{};
  mm.blend = world::effect_blend("SHLDR_4CLR_BLND_MASK_2");
  mm.albedo = 10u;
  world::WorldVisualBatch batch{};
  std::array<uint32_t, 8> slots{10u,
                                11u,
                                world::kNoTexture,
                                world::kNoTexture,
                                world::kNoTexture,
                                world::kNoTexture,
                                world::kNoTexture,
                                world::kNoTexture};
  std::vector<std::array<float, 4>> pcs{{1, 1, 1, 1}, {1, 1, 1, 1}, {0.9f, 0.3f, 0.1f, 1.0f}};
  world::refine_fm3_material_and_batch("SHLDR_4CLR_BLND_MASK_2", "", slots, pcs, {}, false, mm, batch);
  expect(mm.blend == world::Blend::kOpaque, "SHLDR_4CLR_BLND_MASK_2 forced kOpaque");

  // UI_BARR_SHAD_DIFF_SPEC_NORM_NOLM_2 binds slot[1] as normal_map.
  world::MeshMaterial mb{};
  mb.albedo = 10u;
  world::WorldVisualBatch b2{};
  world::refine_fm3_material_and_batch("UI_BARR_SHAD_DIFF_SPEC_NORM_NOLM_2", "greyrock_plain", slots, {}, {}, false, mb,
                                       b2);
  expect(mb.normal_map == 11u, "UI_BARR_SHAD_*_NORM binds slot[1] normal_map");
}

void test_image_decoders_and_fm3_particle_xml() {
  // 1. 2x2 uncompressed 32-bit BGRA TGA (top-down).
  std::vector<uint8_t> tga(18u + 16u, 0u);
  tga[2] = 2u;   // raw true-color
  tga[12] = 2u;  // w = 2
  tga[14] = 2u;  // h = 2
  tga[16] = 32u;
  tga[17] = 0x20u;  // top-down
  // Pixel 0: B=10, G=20, R=30, A=200
  tga[18] = 10u;
  tga[19] = 20u;
  tga[20] = 30u;
  tga[21] = 200u;
  fh1::RgbaImage img{};
  expect(world::decode_image_bytes_to_rgba(tga, "particle_smoke.tga", img), "decode uncompressed 32-bit TGA");
  expect(img.width == 2u && img.height == 2u && img.rgba[0] == 30u && img.rgba[1] == 20u && img.rgba[2] == 10u &&
             img.rgba[3] == 200u,
         "TGA BGRA->RGBA channel order exact");

  // 2. 2x2 uncompressed 32-bit BGRA DDS.
  std::vector<uint8_t> dds(128u + 16u, 0u);
  std::memcpy(dds.data(), "DDS ", 4u);
  dds[12] = 2u;  // h = 2
  dds[16] = 2u;  // w = 2
  dds[88] = 32u;
  dds[128] = 40u;
  dds[129] = 50u;
  dds[130] = 60u;
  dds[131] = 180u;
  fh1::RgbaImage dimg{};
  expect(world::decode_image_bytes_to_rgba(dds, "treadmark.dds", dimg), "decode uncompressed 32-bit DDS");
  expect(dimg.width == 2u && dimg.height == 2u && dimg.rgba[0] == 60u && dimg.rgba[3] == 180u, "DDS RGBA exact");

  // NC-W3-3: truncated garbage rejected cleanly.
  std::vector<uint8_t> junk{1, 2, 3, 4, 5};
  fh1::RgbaImage bad{};
  expect(!world::decode_image_bytes_to_rgba(junk, "corrupt.tga", bad), "NC-W3-3: corrupt image rejected");

  // 3. FM3 scalar <Size value="0.740001" .../> particle XML.
  const char* fm3_xml = R"(
    <Effect budget="200">
      <EmitterProperties type="SuperSpray">
        <Size value="0.740001" variation="0.200000" growfor="0.350000" fadefor="0.200000"/>
      </EmitterProperties>
      <Render><ParticleType value="BillboardedQuad"><Texture value="Particle_Smoke.tga"/></ParticleType></Render>
    </Effect>
  )";
  world::ParticleEffectDef def{};
  expect(world::parse_particle_effect_xml(fm3_xml, "tiresmoke", def), "FM3 scalar Size XML parsed");
  expect(near_f(def.size_x, 0.740001f) && near_f(def.size_y, 0.740001f), "FM3 scalar Size value applied");
  expect(def.texture_name == "particle_smoke.xds", "FM3 .tga normalized to canonical .xds key");
}

void test_driver_zip_classification() {
  carview::rival_drivers::DriverZipMembers dm{};
  // FH2 alphabetical order puts apendagesnml.xds BEFORE diffuseapendages01.xds!
  carview::rival_drivers::classify_driver_zip_member(dm, "apendagesnml.xds", "apendagesnml.xds");
  carview::rival_drivers::classify_driver_zip_member(dm, "apendagesnml01.xds", "apendagesnml01.xds");
  expect(dm.hands_tex_mem.empty(), "NC-W3-4: apendagesnml*.xds must NEVER match hands_tex_mem");
  carview::rival_drivers::classify_driver_zip_member(dm, "diffuseapendages01.xds", "diffuseapendages01.xds");
  expect(dm.hands_tex_mem == "diffuseapendages01.xds", "diffuseapendages01.xds matched for hands_tex_mem");

  // Fallback to basicdiffuse01.xds when driver01_d.xds is absent.
  carview::rival_drivers::classify_driver_zip_member(dm, "basicdiffuse01.xds", "basicdiffuse01.xds");
  expect(dm.tex_mem == "basicdiffuse01.xds", "basicdiffuse01.xds fallback matched");
  carview::rival_drivers::classify_driver_zip_member(dm, "driver01_d.xds", "driver01_d.xds");
  expect(dm.tex_mem == "driver01_d.xds", "driver01_d.xds takes priority over basicdiffuse01.xds");
}

std::filesystem::path find_fh2_iso() {
  if (const char* env = std::getenv("SHIFT_FH2_ISO"); env && *env && std::filesystem::exists(env)) return env;
  const std::filesystem::path d("E:/roms/xbox360/Forza Horizon 2 (USA) (En,Ja,Fr,De,Es,It,Pt,Zh,Pl,Ru).iso");
  return std::filesystem::exists(d) ? d : std::filesystem::path{};
}

std::filesystem::path find_fm3_disc1() {
  if (const char* env = std::getenv("SHIFT_FM3_DISC1"); env && *env && std::filesystem::exists(env)) return env;
  const std::filesystem::path d("C:/Users/neri/code/cobalt-shift/.local/game/disc");
  return std::filesystem::exists(d / "media") ? d : std::filesystem::path{};
}

bool mount_disc_or_dir(shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& path, std::string* err) {
  std::shared_ptr<shift::vfs::IMountSource> src =
      std::filesystem::is_directory(path)
          ? std::shared_ptr<shift::vfs::IMountSource>(shift::vfs::DirectoryMount::open(path, err))
          : std::shared_ptr<shift::vfs::IMountSource>(shift::vfs::XisoMount::open(path, err));
  if (!src) return false;
  vfs.mount(std::move(src), shift::vfs::MountLayer::kBaseDisc);
  return true;
}

int run_corpus_tests() {
  const auto fh2_iso = find_fh2_iso();
  const auto fm3_disc = find_fm3_disc1();
  if (fh2_iso.empty() && fm3_disc.empty()) return 77;

  if (!fh2_iso.empty()) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    expect(mount_disc_or_dir(vfs, fh2_iso, &err), "FH2 ISO mounted in VFS");
    // 1. Particles 100% VFS
    world::ParticleLibrary plib;
    expect(world::load_particle_library_from_vfs(plib, vfs, "anthem", "anthem", &err), "FH2 VFS particles loaded");
    expect(plib.effects().size() >= 100u, "FH2 effects count >= 100");
    const auto xnames = plib.xds_names();
    expect(!xnames.empty(), "FH2 effects.zip has .xds textures");
    fh1::RgbaImage ptex{};
    expect(!xnames.empty() && plib.decode_texture(xnames.front(), ptex) && ptex.width > 0u, "FH2 particle XDS decoded");
    fh1::RgbaImage missing{};
    expect(!plib.decode_texture("definitely_missing_texture_999.xds", missing), "NC-C1: missing FH2 texture fails");

    // 2. Spectators & AnimatedObjects (including Red Arrows Air Display Team!) 100% VFS
    world::SpectatorCatalog cat;
    expect(world::load_spectator_catalog_from_vfs(cat, vfs, &err), "FH2 VFS spectator catalog loaded");
    expect(cat.has_3d_spectators() && cat.assets.size() >= 10u, "FH2 3D spectators decoded via VFS");
    expect(cat.pgeo_objects.size() >= 50u, "FH2 animatedobjects.zip .pgeos decoded via VFS");
    const auto* ra = cat.find_pgeo("red_arrows");
    expect(ra != nullptr && ra->category == world::AnimatedPgeoCategory::kAircraft,
           "FH2 red_arrows.pgeo decoded & classified as kAircraft");

    // 3. FH2 retail treadmark.xds 100% VFS
    std::vector<uint8_t> tm_bytes;
    fh1::RgbaImage tm{};
    expect(vfs.read_file("media/tracks/treadmark.xds", tm_bytes, nullptr) &&
               world::decode_image_bytes_to_rgba(tm_bytes, "treadmark.xds", tm) && tm.width >= 128u,
           "FH2 media/tracks/treadmark.xds decoded via VFS");
  }

  if (!fm3_disc.empty()) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    expect(mount_disc_or_dir(vfs, fm3_disc, &err), "FM3 Disc 1 mounted in VFS");
    // 1. FM3 loose media/effects/*.xml + *.tga
    world::ParticleLibrary plib;
    expect(world::load_particle_library_from_vfs(plib, vfs, "crownjewel", "crownjewel", &err),
           "FM3 loose VFS particles loaded");
    const auto* ts = plib.find_effect("tiresmoke");
    expect(ts != nullptr && ts->size_x > 0.70f, "FM3 tiresmoke.xml parsed with scalar Size");
    fh1::RgbaImage smoke_tex{};
    expect(ts != nullptr && plib.decode_texture(ts->texture_name, smoke_tex) && smoke_tex.width >= 32u,
           "FM3 particle_smoke.tga decoded via VFS");

    // 2. FM3 Spectators.zip (with .dds.xds already in <texture name="Adam_01.dds.xds"/>!)
    world::SpectatorCatalog cat;
    expect(world::load_spectator_catalog_from_vfs(cat, vfs, &err), "FM3 VFS spectator catalog loaded");
    expect(cat.has_3d_spectators() && cat.assets.size() >= 10u && cat.sit_assets.size() >= 10u,
           "FM3 standing & sitting spectators decoded via VFS");
    expect(cat.has_impostor_sprites, "FM3 sprites.xds decoded via VFS");

    // 3. FM3 loose media/treadmark.dds & loose media/cars/driver/driver.skinbin
    std::vector<uint8_t> dds_bytes, skin_bytes;
    fh1::RgbaImage tm{};
    expect(vfs.read_file("media/treadmark.dds", dds_bytes, nullptr) &&
               world::decode_image_bytes_to_rgba(dds_bytes, "treadmark.dds", tm) && tm.width >= 64u,
           "FM3 media/treadmark.dds decoded via VFS");
    world::SpectatorMeshLod drv{};
    expect(vfs.read_file("media/cars/driver/driver.skinbin", skin_bytes, nullptr) &&
               world::parse_skinbin(skin_bytes, drv, 0) && drv.vertices.size() >= 500u,
           "FM3 loose driver.skinbin parsed via VFS");
  }
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--corpus") corpus = true;
  }
  if (corpus) return run_corpus_tests();
  test_cockpit_shader_settings();
  test_fm3_rmb_layouts_and_materials();
  test_image_decoders_and_fm3_particle_xml();
  test_driver_zip_classification();
  if (g_failures == 0) std::printf("wave3_cockpit_vfs_l5_tests: PASS\n");
  return g_failures == 0 ? 0 : 1;
}
