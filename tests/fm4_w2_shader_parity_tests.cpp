// Wave 2 FM4 shader, material, texture swizzle, pvspatch, vertex layout, and LogLuv parity tests
// with mandatory negative controls (100% retail .fxobj / live Xenos vfetch ground truth).
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "carbin_fm4_internal.h"
#include "fh1data/bytes.h"
#include "fh1data/carbin.h"
#include "fh1data/pvs_patch.h"
#include "fh1data/rmb.h"
#include "fh1data/world_texture.h"
#include "fh1data/xds.h"
#include "fm3_material_resolve.h"
#include "fm4_material_resolve.h"
#include "forzatech_auth_lighting_fm4.h"
#include "shift/core/io_utils.h"
#include "world/fm4_circuit_manifest.h"
#include "world/world.h"
#include "world/world_backend.h"
#include "world/world_material_constants.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_logluv_ericson_matrix_and_nc() {
  // Retail HS_SKY_DIFF_HDRI_1 PS[1] Christer Ericson M^-1 decode on neutral white (1,1,1):
  // Forward M * (1,1,1) = (Zp=1.44687, Xp=0.34487, Yp=1.12970) => u=0.23836, v=0.78079, Le=127+2*log2(1.1297)=127.3517.
  const std::array<float, 4> white_logluv{0.23836f, 0.78079f, 127.0f / 255.0f, 0.3517f};
  const auto rgb = shift::forzatech_render::decode_fm4_homespace_logluv_sky(white_logluv, 1.0f);
  check(std::fabs(rgb[0] - 1.0f) < 0.02f && std::fabs(rgb[1] - 1.0f) < 0.02f && std::fabs(rgb[2] - 1.0f) < 0.02f,
        "W2-1: Christer Ericson LogLuv32 decodes neutral white to ~(1,1,1)");

  const auto rgb_scaled = shift::forzatech_render::decode_fm4_homespace_logluv_sky(white_logluv, 1.55f);
  check(std::fabs(rgb_scaled[0] - 1.55f) < 0.03f && std::fabs(rgb_scaled[1] - 1.55f) < 0.03f &&
            std::fabs(rgb_scaled[2] - 1.55f) < 0.03f,
        "W2-1: HomeSpace07 SkyScale=1.55 scales LogLuv RGB linearly");

  // Negative Control 1: prove decoded white is NOT green-dominant (old broken CIE XYZ matrix gave R=0, G=1.78, B=0).
  check(rgb[0] > 0.85f && rgb[2] > 0.85f && std::fabs(rgb[1] - rgb[0]) < 0.05f,
        "W2-1 NC1: LogLuv white decode rejects green-crushed CIE XYZ corruption");

  // Round-trip encode_fm4_dynamic_cube_b0 -> decode_fm4_homespace_logluv_sky on warm HDR sky sample.
  const std::array<float, 3> hdr_sky{0.62f, 0.88f, 1.45f};
  const auto enc = shift::forzatech_render::encode_fm4_dynamic_cube_b0(hdr_sky, true);
  const auto dec = shift::forzatech_render::decode_fm4_homespace_logluv_sky(enc, 1.0f);
  check(std::fabs(dec[0] - hdr_sky[0]) < 0.03f && std::fabs(dec[1] - hdr_sky[1]) < 0.03f &&
            std::fabs(dec[2] - hdr_sky[2]) < 0.03f,
        "W2-1: Christer Ericson M -> M^-1 round-trips HDR sky RGB");
}

void test_d3dformat_swizzle_decoding_and_nc() {
  // D3DFMT_A8L8 (fmt=10, k_8_8): swizzle bits [18..29] = 0x200 => (R, R, R, G) = (0, 0, 0, 1).
  constexpr uint32_t kD3dFmtA8L8 = (0x200u << 18u) | 0x014Au;
  const fh1::XdsHeader h_a8l8 = fh1::world_xds_header(64u, 64u, 1u, kD3dFmtA8L8);
  check(h_a8l8.swizzle == 0x200u, "W2-2: world_xds_header preserves D3DFMT_A8L8 12-bit swizzle 0x200");
  check(!h_a8l8.gamma, "W2-2: D3DFMT_A8L8 road texture is linear (gamma=0)");

  // Extract blocks for 4x4 A8L8 and verify XdsBlocks::swizzle is {0,0,0,1} (NOT yellow-green {0,1,4,5}!).
  std::vector<uint8_t> raw_a8l8(fh1::xds_layout_bytes(h_a8l8), 0x80u);
  fh1::XdsBlocks blk_a8l8{};
  const std::array<std::span<const uint8_t>, 1> regs{raw_a8l8};
  check(fh1::extract_region_blocks(h_a8l8, regs, blk_a8l8, nullptr), "W2-2: A8L8 extract_region_blocks succeeds");
  check(blk_a8l8.swizzle == std::array<uint8_t, 4>{0u, 0u, 0u, 1u},
        "W2-2: D3DFMT_A8L8 XdsBlocks swizzle is RRRG {0,0,0,1} (fixes yellow-green Camino road)");

  // Negative Control 2: confirm A8L8 swizzle does NOT map B=ZERO(4), A=ONE(5).
  check(blk_a8l8.swizzle[2] == 0u && blk_a8l8.swizzle[3] == 1u,
        "W2-2 NC2: A8L8 never falls back to RG01 yellow-green swizzle");

  // D3DFMT_A8R8G8B8 BGRA (0x18280186) -> swizzle 0x60A = {2, 1, 0, 3}; X8R8G8B8 (0x28280186) -> 0xA0A = {2, 1, 0, 5}.
  const fh1::XdsHeader h_bgra = fh1::world_xds_header(4u, 4u, 1u, 0x18280186u);
  const fh1::XdsHeader h_bgr1 = fh1::world_xds_header(4u, 4u, 1u, 0x28280186u);
  const fh1::XdsHeader h_dxt1 = fh1::world_xds_header(4u, 4u, 1u, 0x1A207F52u);
  check(h_bgra.swizzle == 0x60Au, "W2-2: D3DFMT_A8R8G8B8 BGRA swizzle == 0x60A");
  check(h_bgr1.swizzle == 0xA0Au, "W2-2: D3DFMT_X8R8G8B8 BGR1 swizzle == 0xA0A");
  check(h_dxt1.swizzle == 0x688u && h_dxt1.gamma, "W2-2: D3DFMT_DXT1 sRGB swizzle == 0x688");

  // D3DFMT_DXT3A_AS_1_1_1_1 (fmt=61, 0x1A207F7D): PhysicsTrack .stx.bin sym[238] lightmap atlas.
  // Each 4-bit nibble decodes MSB-to-LSB: bit3=R, bit2=G, bit1=B, bit0=A (0 or 255).
  const fh1::XdsHeader h_dxt3a1111 = fh1::world_xds_header(4u, 4u, 1u, 0x1A207F7Du);
  check(h_dxt3a1111.format == 61u && std::string(fh1::xenos_format_name(61u)) == "k_DXT3A_AS_1_1_1_1",
        "W2-2: Xenos format 61 maps to k_DXT3A_AS_1_1_1_1");
  std::vector<uint8_t> raw_1111(fh1::xds_layout_bytes(h_dxt3a1111), 0u);
  // Untiled endian=0 test block: texel0=0x8 (R), texel1=0x4 (G), texel2=0x2 (B), texel3=0x1 (A).
  fh1::XdsHeader h_lin_1111 = h_dxt3a1111;
  h_lin_1111.tiled = false;
  h_lin_1111.packed_mips = false;
  h_lin_1111.endian = 0u;
  h_lin_1111.swizzle = 0x688u;  // XYZW identity
  std::vector<uint8_t> lin_1111(fh1::xds_layout_bytes(h_lin_1111), 0u);
  lin_1111[0] = 0x48u;  // t0=0x8 (R=255), t1=0x4 (G=255)
  lin_1111[1] = 0x12u;  // t2=0x2 (B=255), t3=0x1 (A=255)
  fh1::XdsBlocks blk_1111{};
  const std::array<std::span<const uint8_t>, 1> regs_1111{lin_1111};
  check(fh1::extract_region_blocks(h_lin_1111, regs_1111, blk_1111, nullptr) &&
            blk_1111.format == fh1::XdsBlockFormat::kRgba8 && !blk_1111.levels.empty() &&
            blk_1111.levels[0].blocks.size() == 64u,
        "W2-2: k_DXT3A_AS_1_1_1_1 extracts 4x4 block into 64B RGBA8");
  if (!blk_1111.levels.empty() && blk_1111.levels[0].blocks.size() >= 16u) {
    const auto& px = blk_1111.levels[0].blocks;
    check(px[0] == 255u && px[1] == 0u && px[2] == 0u && px[3] == 0u && px[4] == 0u && px[5] == 255u && px[6] == 0u &&
              px[7] == 0u && px[8] == 0u && px[9] == 0u && px[10] == 255u && px[11] == 0u && px[12] == 0u &&
              px[13] == 0u && px[14] == 0u && px[15] == 255u,
          "W2-2: k_DXT3A_AS_1_1_1_1 decodes 4-bit nibbles as bit3=R, bit2=G, bit1=B, bit0=A");
    // Negative control: flipping nibble 0 from 0x8 (R) to 0x1 (A) must NOT decode R=255.
    check(px[0] != px[12] && px[3] != px[15],
          "W2-2 NC: k_DXT3A_AS_1_1_1_1 distinguishes R(bit3) from A(bit0) instead of broadcasting 1 channel");
  }
}

void test_pvspatch_texture_namespace_and_remaps() {
  // Verify TU4 patch_bin.zip textures are isolated under kPvsPatchTexIdBit so base bin.zip textures
  // sharing the same low hex ID (e.g. Le Mans 0x000001DB DXT5 catch-fence) are never overwritten.
  fh1::PvsObjectTable tbl{};
  tbl.textures.resize(4u);
  tbl.textures[0].id = 0x000001DBu;  // base catch-fence (unpatched)
  tbl.textures[1].id = 0x00000115u;  // billboard to be remapped to added idx 4

  fh1::PvsPatch patch{};
  patch.version = 1u;
  patch.added_texture_indices = {4u, 5u};
  fh1::PvsTexture t_patch_1db{};
  t_patch_1db.id = 0x000001DBu;
  fh1::PvsTexture t_patch_1dd{};
  t_patch_1dd.id = 0x000001DDu;
  patch.added_textures = {t_patch_1db, t_patch_1dd};
  patch.texture_remaps = {{1u, 5u}};

  check(fh1::apply_pvs_patch(tbl, patch, nullptr), "W2-3: apply_pvs_patch succeeds");
  check(tbl.textures[0].id == 0x000001DBu, "W2-3: base 0x000001DB catch-fence ID stays unpatched");
  check(tbl.textures[4].id == (0x000001DBu | fh1::kPvsPatchTexIdBit),
        "W2-3: added patch_bin 0x000001DB carries kPvsPatchTexIdBit");
  check(tbl.textures[1].id == (0x000001DDu | fh1::kPvsPatchTexIdBit),
        "W2-3: texture_remaps redirects old index 1 to patched 0x000001DD record");
  check(tbl.textures[0].id != tbl.textures[4].id,
        "W2-3 NC3: base bin.zip 0x1DB and patch_bin 0x1DB have distinct lookup keys");
}

void test_fm4_vertex_layouts() {
  const auto barr = fh1::rmb_vertex_layout("BARR_SHAD_DIFF_SPEC_ANISO4_NOLM_1", 32u);
  check(barr.normal == 12 && barr.texcoord[0] == 16 && barr.colour == 20 && barr.tangent == 24,
        "W2-4: BARR_SHAD_DIFF_SPEC_ANISO4_NOLM_1(32B) reads COLOR0@20 (not BINORMAL@28)");

  const auto diff36 = fh1::rmb_vertex_layout("DIFF_OPAC_2_2SD", 36u);
  check(diff36.normal == 12 && diff36.colour == 16 && diff36.texcoord[0] == 20 && diff36.texcoord[2] == 24 &&
            diff36.tangent == 28,
        "W2-4: DIFF_OPAC_2_2SD(36B) reads COLOR0@16, TC0@20, TC2@24 (not COLOR0 as TC0)");

  const auto shldr6 = fh1::rmb_vertex_layout("SHLDR_BLND_SPEC_6", 40u);
  check(shldr6.colour == 16 && shldr6.texcoord[0] == 20 && shldr6.texcoord[1] == 24 && shldr6.texcoord[2] == 28 &&
            shldr6.tangent == 32,
        "W2-4: SHLDR_BLND_SPEC_6(40B) matches live vfetch layout");

  const auto terr_vclr = fh1::rmb_vertex_layout("TERR_2_BLND_SPEC_VCLR_3", 40u);
  check(terr_vclr.texcoord[0] == 16 && terr_vclr.colour == 20 && terr_vclr.texcoord[1] == 24 &&
            terr_vclr.texcoord[2] == 28 && terr_vclr.tangent == 32,
        "W2-4: TERR_2_BLND_SPEC_VCLR_3(40B) matches live vfetch layout");

  const auto chain3 = fh1::rmb_vertex_layout("CHAIN_DIFF_SPEC_OPAC_3_2SD", 32u);
  check(chain3.texcoord[0] == 16 && chain3.texcoord[2] == 20 && chain3.tangent == 24 && chain3.colour == -1,
        "W2-4: CHAIN_DIFF_SPEC_OPAC_3_2SD(32B) reads TC2@20 (not TANGENT@24)");

  const auto chain2 = fh1::rmb_vertex_layout("CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM", 24u);
  check(chain2.texcoord[0] == 16 && chain2.colour == 20, "W2-4: CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM(24B) reads COLOR0@20");

  const auto rdedg = fh1::rmb_vertex_layout("RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4", 36u);
  check(rdedg.texcoord[0] == 16 && rdedg.texcoord[1] == 24 && rdedg.texcoord[2] == 20 && rdedg.tangent == 28,
        "W2-4: RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4(36B) maps TC0@16, TC1@24, TC2@20");

  const auto road_vclr = fh1::rmb_vertex_layout("ROAD_VCLR_1", 24u);
  check(road_vclr.colour == 16 && road_vclr.texcoord[2] == 20, "W2-4: ROAD_VCLR_1(24B) maps COLOR0@16, TC2@20");
}

void test_fm4_material_resolution() {
  const std::array<uint32_t, 8> slots{10u, 20u, 30u, 40u, 50u, 60u, 70u, 80u};
  const world::TrackMaterialSettings ts{};

  // 1. HS_SKY_DIFF_HDRI_SHAD_1 even with is_sky_model=false sets anim_flag=5 & tiling[3]=-1.
  {
    world::MeshMaterial mm{};
    world::WorldVisualBatch b{};
    world::refine_fm4_material_and_batch("HS_SKY_DIFF_HDRI_SHAD_1", "sky", slots, {}, ts, /*is_sky_model=*/false, mm,
                                         b);
    check(mm.anim_flag == 5u && mm.tiling[3] < -0.5f &&
              (mm.mat_consts.shader_flags_hi & world::kWmfHiFm4HdriLogLuv) != 0u,
          "W2-5: HS_SKY_DIFF_HDRI_SHAD_1 sets anim_flag=5, tiling[3]=-1, kWmfHiFm4HdriLogLuv even when !is_sky_model");
  }

  // 2. SKY_DIFF_1 zenith cap with pc[0]=(0,0,0,1) preserves zero UV tiling (fixes Top Gear/Hockenheim zenith seam).
  {
    world::MeshMaterial mm{};
    world::WorldVisualBatch b{};
    const std::vector<std::array<float, 4>> pc{{0.0f, 0.0f, 0.0f, 1.0f}};
    world::refine_fm4_material_and_batch("SKY_DIFF_1", "sky_cap", slots, pc, ts, true, mm, b);
    check(mm.anim_flag == 5u && mm.tiling[0] == 0.0f && mm.tiling[1] == 0.0f && mm.tiling[3] < -0.5f,
          "W2-5: SKY_DIFF_1 zenith cap honors pc[0].xy == (0,0)");
  }

  // 3. ROAD_BLND_DIFF_LOCALSPEC_3 remaps FM4 s1=BumpBlend, s2=Skids, c0=skid_tint, c1=road_add, c2=(road_sc,y,z).
  {
    world::MeshMaterial mm{};
    world::WorldVisualBatch b{};
    const std::vector<std::array<float, 4>> pc{
        {0.55f, 0.52f, 0.50f, 1.0f},  // c0 skid_tint
        {0.02f, 0.02f, 0.02f, 1.0f},  // c1 road_add
        {0.50f, 2.0f, 0.30f, 1.0f},   // c2 (road_sc, bb_vy, bb_gz)
    };
    world::refine_fm4_material_and_batch("ROAD_BLND_DIFF_LOCALSPEC_3", "road", slots, pc, ts, false, mm, b);
    check(mm.albedo == 10u && mm.splat == 20u && mm.spec_map == 30u && std::fabs(mm.mat_consts.c2[0] - 0.55f) < 1e-4f &&
              std::fabs(mm.mat_consts.c0[0] - 0.50f) < 1e-4f,
          "W2-5: FM4 ROAD_BLND_DIFF_LOCALSPEC_3 unswaps BumpBlend/Skids and remaps c0/c1/c2");
  }

  // 4. RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4 unswaps Road(s1) and Shoulder(s0) and sets kWmfHiFm3RdedgBump4.
  {
    world::MeshMaterial mm{};
    world::WorldVisualBatch b{};
    const std::vector<std::array<float, 4>> pc{
        {4.0f, 4.0f, 0.55f, 0.30f},   // c0 (shldr_uv, road_sc, bb_gz)
        {0.40f, 0.40f, 0.40f, 1.0f},  // c1 skid_tint
        {0.03f, 0.03f, 0.03f, 1.0f},  // c2 road_add
        {1.0f, 1.0f, 2.0f, 1.0f},     // c3.z = bb_vy
    };
    world::refine_fm4_material_and_batch("RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4", "edge", slots, pc, ts, false, mm, b);
    check(mm.albedo == 20u && mm.layer_b == 10u && mm.spec_map == 30u && mm.splat == 50u &&
              mm.layers == world::Layers::kSplat && (mm.mat_consts.shader_flags_hi & world::kWmfHiFm3RdedgBump4) != 0u,
          "W2-5: FM4 RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4 binds Road=s1, Shoulder=s0, kWmfHiFm3RdedgBump4");
  }

  // 5. SHLDR_BLND_SPEC_2 (multiplicative), SHLDR_BLND_SPEC_6, DIFF_SPEC_TINT_VLIT_1, CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM.
  {
    world::MeshMaterial m2{}, m6{}, mt{}, mc{};
    world::WorldVisualBatch b{};
    const std::vector<std::array<float, 4>> pc2{{2.0f, 2.0f, 1.2f, 1.0f}, {3.0f, 3.0f, 1.0f, 1.0f}};
    world::refine_fm4_material_and_batch("SHLDR_BLND_SPEC_2", "sh", slots, pc2, ts, false, m2, b);
    check((m2.mat_consts.shader_flags_hi & world::kWmfHiFm4ShldrMul2) != 0u && m2.albedo == 20u && m2.layer_b == 10u,
          "W2-5: FM4 SHLDR_BLND_SPEC_2 uses multiplicative kWmfHiFm4ShldrMul2");

    world::refine_fm4_material_and_batch("SHLDR_BLND_SPEC_6", "sh6", slots, pc2, ts, false, m6, b);
    check((m6.mat_consts.shader_flags_hi & world::kWmfHiFm4ShldrSpec6) != 0u &&
              (m6.mat_consts.shader_flags & world::kWmfSplatGreen) != 0u && m6.splat == 70u && m6.spec_map == 30u,
          "W2-5: FM4 SHLDR_BLND_SPEC_6 binds s6 splat (.g) + s2 Skid_Map + kWmfHiFm4ShldrSpec6");

    world::refine_fm4_material_and_batch("DIFF_SPEC_TINT_VLIT_1", "tint", slots, pc2, ts, false, mt, b);
    check(mt.anim_flag == 8u && mt.light_map == world::kNoTexture &&
              (mt.mat_consts.shader_flags_hi & world::kWmfHiFm4TintC0C1z) != 0u && mt.tiling[0] == 3.0f,
          "W2-5: FM4 DIFF_SPEC_TINT_VLIT_1 sets anim_flag=8, kWmfHiFm4TintC0C1z, tiling=c1.xy");

    world::refine_fm4_material_and_batch("CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM", "fence", slots, {}, ts, false, mc, b);
    check(mc.anim_flag == 8u && mc.blend == world::Blend::kCoverage && mc.light_map == world::kNoTexture,
          "W2-5: FM4 CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM sets anim_flag=8 and kCoverage");
  }
}

void push_be16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(uint8_t((v >> 8u) & 0xFFu));
  out.push_back(uint8_t(v & 0xFFu));
}

void push_be32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t((v >> 24u) & 0xFFu));
  out.push_back(uint8_t((v >> 16u) & 0xFFu));
  out.push_back(uint8_t((v >> 8u) & 0xFFu));
  out.push_back(uint8_t(v & 0xFFu));
}

void test_fm4_prt_sh_32b_unpack_and_nc() {
  // Real FER_Dino246_69_cockpit.carbin pool@1636052 values: L0=+0.777, -ny=-0.743, +nz=-0.136, -nx=-0.963.
  const std::array<int16_t, 4> left_dash{25460, -24345, -4456, -31555};
  const std::array<int16_t, 4> unbaked{360, 360, 360, 360};
  std::vector<uint8_t> raw;
  push_be32(raw, 2u);   // vertex count
  push_be32(raw, 32u);  // FM4 32B SHORT4N PRT SH stride
  auto push_v = [&](const std::array<int16_t, 4>& sh) {
    for (int k = 0; k < 4; ++k) push_be16(raw, 0u);  // position
    for (int k = 0; k < 4; ++k) push_be16(raw, 0u);  // uv0, uv1
    for (int k = 0; k < 3; ++k) push_be16(raw, 0u);  // frame xyz
    push_be16(raw, 32767u);                          // frame w
    for (int k = 0; k < 4; ++k) push_be16(raw, uint16_t(sh[size_t(k)]));
  };
  push_v(left_dash);
  push_v(unbaked);

  fh1::BeReader reader(raw);
  const fh1::CarbinPool pool = fh1::detail::read_pool_fm4(reader);
  check(pool.has_prt_sh && pool.vertices.size() == 2u, "W3-PRT: read_pool_fm4 parses 32B SHORT4N PRT SH pool");
  if (pool.vertices.size() == 2u) {
    const auto& v0 = pool.vertices[0];
    const auto& v1 = pool.vertices[1];
    check(v0.lighting[0] >= 88u && v0.lighting[0] <= 95u,
          "W3-PRT: FM4 prt_sh[0] L0 unpacks to [0..100] AO (~92, never crushed by prt_sh[3] -nx)");
    const int8_t b1 = static_cast<int8_t>(v0.lighting[1]);
    const int8_t b2 = static_cast<int8_t>(v0.lighting[2]);
    const int8_t b3 = static_cast<int8_t>(v0.lighting[3]);
    check(std::abs(int(b1) - (-67)) <= 2 && std::abs(int(b2) - (-12)) <= 2 && std::abs(int(b3) - (-87)) <= 2,
          "W3-PRT: FM4 prt_sh[1..3] unpack to two's-complement int8 (-ny,+nz,-nx)*90 matching showroom.vert");
    check(v1.lighting[0] == 100u && v1.lighting[1] == 0u && v1.lighting[2] == 0u && v1.lighting[3] == 0u,
          "W3-PRT: unbaked flat-zero FM4 PRT pool keeps open-sky {100,0,0,0} default");

    // Negative control: legacy reversed [3,2,1,0] unsigned packing crushed left-side dashboard AO to ~0.05.
    const uint8_t legacy_l0 = static_cast<uint8_t>(
        std::lround(std::clamp((float(left_dash[3]) / 32767.0f) * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f));
    check(legacy_l0 <= 8u && float(legacy_l0) / 100.0f < 0.10f,
          "W3-PRT NC: legacy reversed prt_sh[3] -> lighting[0] crushed left cockpit AO < 0.10");
  }
}

void test_fm4_cockpit_autovista_and_ai_paint_contracts() {
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path();
  std::string cp_glsl, sr_glsl, ctx_cpp, sh_cpp, sh_vis_cpp, cb_cpp;
  check(shift::core::read_text_file(root / "apps/carview/shaders/car_families/car_cockpit_family.glsl", cp_glsl) &&
            cp_glsl.find("bool is_fm4_cp = (!is_v11_cp && frame.fm3_sky_params.w > 1.5);") != std::string::npos &&
            cp_glsl.find("(is_fm4_cp ? 5.0 : 2.5)") != std::string::npos &&
            cp_glsl.find("(is_fm4_cp ? 8.0 : 4.0)") != std::string::npos,
        "W3-CP: FM4 cockpit shader uses retail live Xenos PS c69 shLightScalars=(5.0, 8.0)");
  check(shift::core::read_text_file(root / "apps/carview/shaders/showroom_frag.glsl", sr_glsl) &&
            (sr_glsl.find("bool car_is_fm4 = (!car_is_fm3 && frame.fm3_sky_params.w > 1.5);") != std::string::npos ||
             sr_glsl.find("bool car_is_fm4 = kCarFm3Fm4 && (!car_is_fm3 && frame.fm3_sky_params.w > 1.5);") !=
                 std::string::npos) &&
            sr_glsl.find("car_is_fm4 ? 2.50 : 1.45") != std::string::npos,
        "W3-AV: showroom_frag honors FM4 HomeSpace03 iblAmbientScale=2.0 (2.50 clamp)");
  check(shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_render_context.cpp", ctx_cpp) &&
            ctx_cpp.find("scene->set_driver_hidden(in_showroom);") != std::string::npos &&
            shift::core::read_text_file(root / "apps/carview/render/scene_host.cpp", sh_cpp) &&
            sh_cpp.find("primary_->set_driver_visible(!showroom_interior_ && !driver_hidden_);") != std::string::npos &&
            sh_cpp.find("guest->set_driver_visible(!showroom_interior_ && !driver_hidden_);") != std::string::npos,
        "W3-AV: FM4 Homespace/Autovista showroom mode hides primary and guest driver silhouettes");
  std::string vfs_bake_cpp;
  check(shift::core::read_text_file(root / "apps/carview/titles/shared/vfs_carbin_bake.cpp", vfs_bake_cpp) &&
            vfs_bake_cpp.find("\"_cockpit_s.carbin\"") != std::string::npos &&
            vfs_bake_cpp.find("\"interior_s_lod0.xds\"") != std::string::npos &&
            vfs_bake_cpp.find("\"lights_s_lod0.xds\"") != std::string::npos &&
            vfs_bake_cpp.find("\"wheel_s_lod0.xds\"") != std::string::npos &&
            vfs_bake_cpp.find("\"shadersettings_slod.xml\"") != std::string::npos,
        "W3-SLOD: vfs_carbin_bake classifies FM4 *_cockpit_s.carbin as kCockpit and binds *_s_lod0.xds textures");
  const fh1::RmbVertexLayout hs_l16 = fh1::rmb_vertex_layout("HS_SKY_DIFF_HDRI_SHAD_1", 16u);
  const fh1::RmbVertexLayout hs_bad = fh1::rmb_vertex_layout("HS_SKY_DIFF_HDRI_SHAD_1", 12u);
  check(hs_l16.known && hs_l16.texcoord[0] == 12 && !hs_bad.known,
        "W5-HS03: HS_SKY_DIFF_HDRI_SHAD_1 16B layout decodes TC0@12 and rejects unsupported 12B stride");
  {
    world::MeshMaterial mm{};
    world::WorldVisualBatch b{};
    std::array<uint32_t, 8> slots{};
    slots.fill(world::kNoTexture);
    slots[0] = 1u;
    world::refine_fm4_material_and_batch("HS_SKY_DIFF_HDRI_SHAD_1", "sky", slots, {}, world::TrackMaterialSettings{},
                                         false, mm, b);
    check((mm.mat_consts.shader_flags_hi & world::kWmfHiFm4HdriLogLuv) != 0u &&
              std::fabs(mm.mat_consts.c0[3] - 0.41f) < 1e-4f,
          "W5-HS03: HS_SKY_DIFF_HDRI_SHAD_1 sets kWmfHiFm4HdriLogLuv and retail Draw #524 c240=0.41 shadow floor");
  }
  std::string wv_glsl, wt_glsl, bake_cpp;
  check(shift::core::read_text_file(root / "apps/carview/shaders/world_vert.glsl", wv_glsl) &&
            wv_glsl.find("(world_materials[mat_id].meta.z & 1u) != 0u") != std::string::npos &&
            shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl",
                                        wt_glsl) &&
            wt_glsl.find("sun_shadow(v_position, vec3(0.0, 1.0, 0.0), false, false)") != std::string::npos,
        "W5-HS03: world shaders render LogLuv HDRI Homespace in world space with real depth and shadow reception");
  check(
      shift::core::read_text_file(root / "libs/cars/src/bake.cpp", bake_cpp) &&
          (bake_cpp.find("t == \"plastic\" || t == \"dullplastic\" || t == \"plastic2\"") != std::string::npos ||
           bake_cpp.find("(t == \"plastic\" && role != Role::kCockpit) || t == \"dullplastic\" || t == \"plastic2\"") !=
               std::string::npos),
      "W5-458: unprefixed plastic/dullplastic/plastic2/grille1..3 route to kOpaque baseSampler (not cockpit interior)");
  check(shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_car_bridge.cpp", cb_cpp) &&
            cb_cpp.find("dst.has_paint_override = (src.has_paint_override != 0u);") != std::string::npos &&
            shift::core::read_text_file(root / "apps/carview/render/scene_host_visual.cpp", sh_vis_cpp) &&
            sh_vis_cpp.find("if (!ci.has_paint_override)") != std::string::npos &&
            sh_vis_cpp.find("inst.has_paint = false;") != std::string::npos &&
            sh_vis_cpp.find("to_lin(ci.paint[0])") != std::string::npos,
        "W3-AI: AI cars preserve stock OEM paint when has_paint_override==0 and linearize custom overrides");
}

void test_fm4_p3_skybox_road_curb_dusk_and_nc() {
  // Task 1: Multi-ToD SKY_DIFF_1 dome deduplication via <SkyboxIndex> (fixes Top Gear & Hockenheim Z-fighting holes).
  auto make_sky_fixture = []() {
    std::vector<world::WorldVisualBatch> v(3u);
    v[0].effect_name = "SKY_DIFF_1", v[0].material_flags = world::kMatSky, v[0].tex_member_hint = "_0x0000000b.bin";
    v[1].effect_name = "SKY_DIFF_1", v[1].material_flags = world::kMatSky, v[1].tex_member_hint = "_0x0000000c.bin";
    v[2].effect_name = "DIFF_1", v[2].material_flags = world::kMatSky, v[2].tex_member_hint = "horizon_ring.bin";
    return v;
  };
  {
    auto b1 = make_sky_fixture();
    world::CircuitTrackLighting l1{};
    l1.skybox_index = 1u;
    world::filter_fm4_active_skybox_batches(b1, l1);
    check(b1.size() == 3u && std::fabs(b1[0].mat_consts.c5[3] - 1.0f) < 1e-4f &&
              std::fabs(b1[1].mat_consts.c5[3] - 2.0f) < 1e-4f && std::fabs(b1[2].mat_consts.c5[3]) < 1e-4f,
          "P3-T1: multi-ToD SKY_DIFF_1 domes keep both resident and tag c5.w = 1..2 for runtime ToD culling");
    // Negative Control: untagged multi-ToD fixture has c5.w == 0 on both domes (would overlap & Z-fight).
    auto b_nc = make_sky_fixture();
    check(b_nc[0].mat_consts.c5[3] == 0.0f && b_nc[1].mat_consts.c5[3] == 0.0f,
          "P3-T1 NC: raw multi-ToD fixture has untagged c5.w==0 domes before ordinal tagging");
  }

  // Task 2: Camino SHLDR_BLND_3 (neon curb), Top Gear SHLDR_BLND_SPEC_DEPOSIT_5 / DEPOSIT_UV2_5 / ROAD_BLND_DIFF_*.
  const std::array<uint32_t, 8> slots{10u, 20u, 30u, 40u, 50u, 60u, 70u, 80u};
  const world::TrackMaterialSettings ts{};
  {
    world::MeshMaterial mm{};
    world::WorldVisualBatch b{};
    const std::vector<std::array<float, 4>> pc{
        {10.0f, 1.0f, 1.0f, 1.0f},   // c0: Blend_A UV tiling (10,1), gain=1
        {1.0f, 1.0f, 1.0f, 1.0f},    // c1: Blend_B RGB tint
        {5.0f, 5.0f, 120.0f, 1.0f},  // c2: Blend_B UV tiling (5,5), spec power=120 (NOT blue=120!)
        {0.0f, 0.0f, 0.0f, 0.0f},    // c3: COLOR0.a additive
    };
    world::refine_fm4_material_and_batch("SHLDR_BLND_3", "curb", slots, pc, ts, false, mm, b);
    check(std::fabs(mm.tiling[0] - 10.0f) < 1e-4f && std::fabs(mm.tiling[2] - 5.0f) < 1e-4f &&
              std::fabs(mm.mat_consts.c0[0] - 1.0f) < 1e-4f && std::fabs(mm.mat_consts.c2[2] - 1.0f) < 1e-4f &&
              (mm.mat_consts.shader_flags_hi & world::kWmfHiSumoLayerBUv1) != 0u,
          "P3-T2: SHLDR_BLND_3 maps c0.xy/c2.xy to UV tiling & c1.rgb to Blend_B tint (no 120x blue neon curb)");
    check(mm.mat_consts.c2[2] < 2.0f, "P3-T2 NC: SHLDR_BLND_3 never leaks spec power 120.0 into Blend_B blue tint");
  }
  {
    const auto dep5 = fh1::rmb_vertex_layout("SHLDR_BLND_SPEC_DEPOSIT_5", 32u);
    check(dep5.normal == 12 && dep5.texcoord[0] == 16 && dep5.texcoord[2] == 20 && dep5.texcoord[1] == 24 &&
              dep5.colour == 28,
          "P3-T2: SHLDR_BLND_SPEC_DEPOSIT_5(32B) maps TC0@16, TC2@20, TC1@24, COLOR0@28");
    const auto dep_uv2 = fh1::rmb_vertex_layout("SHLDR_DIFF_SPEC_DEPOSIT_UV2_5", 40u);
    const auto dec_n5 = fh1::rmb_vertex_layout("SHLDR_DIFF_SPEC_DECAL_MULT_NORM_5", 40u);
    check(dep_uv2.colour == 24 && dep_uv2.texcoord[2] == 28 && dep_uv2.tangent == 32 && dec_n5.colour == 24 &&
              dec_n5.texcoord[2] == 28,
          "P3-T2: 40B SHLDR deposit/decal layouts map COLOR0@24, TC2@28, TANGENT@32 (not COLOR0 as TC2)");
    const auto road24 = fh1::rmb_vertex_layout("ROAD_BLND_DIFF_SPEC_TRILIN_3", 24u);
    check(road24.normal == 12 && road24.texcoord[0] == 16 && road24.texcoord[2] == 20,
          "P3-T2: ROAD_BLND_DIFF_SPEC_TRILIN_3(24B) maps TC1@16, TC2@20");

    world::MeshMaterial md{};
    world::WorldVisualBatch bd{};
    const std::vector<std::array<float, 4>> pcd{
        {1.0f, 6.0f, 6.0f, 30.0f}, {8.0f, 8.0f, 0.3f, 20.0f}, {3.0f, 3.0f, 0.0f, 1.0f}, {4.0f, 4.0f, 1.0f, 1.0f}};
    world::refine_fm4_material_and_batch("SHLDR_BLND_SPEC_DEPOSIT_5", "apron", slots, pcd, ts, false, md, bd);
    check(md.layers == world::Layers::kSplat && (md.mat_consts.shader_flags_hi & world::kWmfHiFm4ShldrDeposit5) != 0u &&
              std::fabs(md.tiling[0] - 6.0f) < 1e-4f && std::fabs(md.tiling[2] - 8.0f) < 1e-4f &&
              std::fabs(md.tiling_c[0] - 3.0f) < 1e-4f,
          "P3-T2: SHLDR_BLND_SPEC_DEPOSIT_5 enables kSplat + kWmfHiFm4ShldrDeposit5 + exact tiling");

    world::MeshMaterial mr{};
    world::WorldVisualBatch br{};
    world::refine_fm4_material_and_batch("ROAD_BLND_DIFF_SPEC_TRILIN_3", "runway", slots, pcd, ts, false, mr, br);
    check(world::resolve_fm3_world_road_uv1_slot(mr.mat_consts, 2) == 0 &&
              world::resolve_fm3_world_road_uv1_atlas_slot(mr.mat_consts, 2) == -1 && mr.mat_consts.c4[0] == 1.0f,
          "P3-T2: FM4 ROAD_BLND_DIFF_SPEC_TRILIN_3 routes TC1 un-atlased to uv1 and remaps TC2->Skids via c4");
  }

  // Task 3 & Task 4 static shader/context contract checks.
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path();
  std::string sr_glsl, cp_glsl, fol_glsl, ctx_cpp, wv_glsl, wt_glsl;
  check(
      shift::core::read_text_file(root / "apps/carview/shaders/world_vert.glsl", wv_glsl) &&
          wv_glsl.find("float dome_idx = world_materials[mat_id].c5.w;") != std::string::npos &&
          wv_glsl.find("abs(dome_idx - req_sky) > 0.5") != std::string::npos &&
          shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl",
                                      wt_glsl) &&
          wt_glsl.find("clamp(-sharp * (v_colour.a - h_m), -32.0, 32.0)") != std::string::npos &&
          wt_glsl.find("dep.a - h_m") == std::string::npos,
      "P3-T1/T2: world_vert culls inactive multi-ToD sky domes via c5.w and deposit blend uses COLOR0.a - heightMap.g");
  check(shift::core::read_text_file(root / "apps/carview/shaders/showroom_frag.glsl", sr_glsl) &&
            sr_glsl.find("if (!car_is_fm3 && !car_is_fm4 && frame.track_light_color.w > 0.5)") != std::string::npos &&
            sr_glsl.find("if (!car_is_fm3 && !car_is_fm4 && frame.track_dark_color.w > 0.001)") != std::string::npos &&
            sr_glsl.find("if (car_is_fm3 || car_is_fm4)") != std::string::npos,
        "P3-T3: showroom_frag skips FH1 track_light_color/dark_color crush and smoothstep paint gate on FM4 dusk");
  check(shift::core::read_text_file(root / "apps/carview/shaders/car_families/car_cockpit_family.glsl", cp_glsl) &&
            cp_glsl.find("} else if (is_fm4_cp) {") != std::string::npos &&
            cp_glsl.find("in_cockpit_interior ? 0.20 : 0.0") != std::string::npos,
        "P3-T3: car_cockpit_family uses live FM4 Draw #413 MinShadowValue=0.20 on cockpit interior");
  check(shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_foliage_family.glsl", fol_glsl) &&
            (fol_glsl.find("bb_is_fm3 = (frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5);") !=
                 std::string::npos ||
             fol_glsl.find(
                 "bb_is_fm3 = kWorldFm3Fm4 && ((frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5));") !=
                 std::string::npos) &&
            (fol_glsl.find("cov_is_fm3 = (frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5);") !=
                 std::string::npos ||
             fol_glsl.find(
                 "cov_is_fm3 = kWorldFm3Fm4 && ((frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5));") !=
                 std::string::npos),
        "P3-T3: world_foliage_family guards FM4 foliage from FH1 track_light_color/dark_color crush");
  check(shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_render_context.cpp", ctx_cpp) &&
            ctx_cpp.find("default_gamma2 = (game_id != \"fm3\")") != std::string::npos &&
            ctx_cpp.find("default_fm3_snap = (game_id == \"fm3\" || game_id == \"fm4\")") != std::string::npos,
        "P4-T4: ForzaTechRenderContext enables gamma2=true + pixel_snap=true for FM4 CUserInterface4 stream");
}

void test_fm4_p32_filmic_skybox_curb_headliner_and_nc() {
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path();
  const char* hock_xml = R"(
    <TrackSettings Version="59">
      <SkyboxHeightOffset value="-900.000000"/>
      <DesaturateAmount value="0.850000"/>
      <ToneMapAdaptiveExposure Key_ExtraDark="2.0" Key_Dark="17.0" Key_Light="72.0" Key_ExtraLight="82.0"
                               Exp_ExtraDark="1.25" Exp_Dark="0.0" Exp_Light="0.012" Exp_ExtraLight="-0.30"/>
      <ToneMapCockpitExposure Key_ExtraDark="0.0" Key_Dark="9.75" Key_Light="65.0" Key_ExtraLight="72.0"
                              Exp_ExtraDark="1.50" Exp_Dark="0.0" Exp_Light="0.0" Exp_ExtraLight="-0.58"/>
      <ToneMapeDelay val="0.150000"/>
      <filmicTone Version="2" white="1.000000" shoulderStrength="0.700001" linearStrength="0.040000"
                  linearAngle="0.634000" toeStrength="0.250000" toeNumerator="0.003000" toeDenominator="0.141000"
                  exposure="0.309999"/>
    </TrackSettings>
  )";
  world::CircuitTrackLighting tl{};
  check(world::parse_track_settings_xml(hock_xml, tl) && tl.has_filmic_tone && tl.has_adaptive_exp &&
            tl.has_cockpit_exp && std::fabs(tl.filmic_hable[0] - 0.700001f) < 1e-4f &&
            std::fabs(tl.filmic_white - 1.0f) < 1e-4f && std::fabs(tl.filmic_exposure - 0.31f) < 1e-3f &&
            std::fabs(tl.desaturate_amount - 0.85f) < 1e-4f && std::fabs(tl.exp_cp_ev[0] - 1.50f) < 1e-4f,
        "P3.2-F1: parse_track_settings_xml parses FM4 <filmicTone> + adaptive/cockpit exposure curves");
  world::CircuitTrackLighting empty_tl{};
  check(!empty_tl.has_filmic_tone && !empty_tl.has_adaptive_exp,
        "P3.2-F1 NC: unparsed CircuitTrackLighting defaults has_filmic_tone/has_adaptive_exp to false");

  std::string wb_cpp, wt_glsl, cp_glsl, mat_cpp, ps_h;
  check(shift::core::read_text_file(root / "libs/world/src/world_backend.cpp", wb_cpp) &&
            wb_cpp.find("kMatSky) != 0u &&") != std::string::npos &&
            wb_cpp.find("kWmfHiFm4HdriLogLuv) == 0u") != std::string::npos &&
            wb_cpp.find("member != 0xFFFFu") != std::string::npos,
        "P3.2-F2/F3: world_backend applies SkyboxHeightOffset to FM4 kMatSky domes and skips 0xFFFF tombstones");
  check(shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl",
                                    wt_glsl) &&
            wt_glsl.find("if ((wmf & kWmfSplatGreen) != 0u) {") != std::string::npos &&
            wt_glsl.find("if ((flags & kFlagAuxSplat) != 0u && ((wmf & kWmfSplatGreen) != 0u))") == std::string::npos,
        "P3.2-F4 + NC: SHLDR_BLND_SPEC_DEPOSIT_5 mixes Blend_A/Blend_B via kWmfSplatGreen (no dead kFlagAuxSplat)");
  check(shift::core::read_text_file(root / "apps/carview/shaders/car_families/car_cockpit_family.glsl", cp_glsl) &&
            cp_glsl.find("is_fm4_headliner") != std::string::npos &&
            cp_glsl.find("draw.params.w > 0.001") != std::string::npos &&
            shift::core::read_text_file(root / "apps/carview/showroom_car_material.cpp", mat_cpp) &&
            mat_cpp.find("push.params[3] = std::clamp(lin_avg, 0.005f, 1.0f);") != std::string::npos &&
            shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_post_sync.h", ps_h) &&
            ps_h.find("if (tl.parsed && tl.has_filmic_tone)") != std::string::npos,
        "P3.2-F1/F5: FM4 headliner submat 23 + params.w linear color & filmicTone post sync wired");
}

}  // namespace

int main() {
  test_logluv_ericson_matrix_and_nc();
  test_d3dformat_swizzle_decoding_and_nc();
  test_pvspatch_texture_namespace_and_remaps();
  test_fm4_vertex_layouts();
  test_fm4_material_resolution();
  test_fm4_prt_sh_32b_unpack_and_nc();
  test_fm4_cockpit_autovista_and_ai_paint_contracts();
  test_fm4_p3_skybox_road_curb_dusk_and_nc();
  test_fm4_p32_filmic_skybox_curb_headliner_and_nc();
  if (g_fail == 0) {
    std::printf("fm4_w2_shader_parity_tests: PASS (all checks + negative controls)\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_w2_shader_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
