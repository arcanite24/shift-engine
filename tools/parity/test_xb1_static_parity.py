"""Unit tests & mandatory static negative controls (NC-S1, NC-S2, NC-S3, NC-S8)
for clean-room FH2 Xbox One static parity tooling under `tools/parity/xb1/`.
"""
from __future__ import annotations

import hashlib
import struct
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
XB1_TOOLS = REPO_ROOT / "tools" / "parity" / "xb1"
if str(XB1_TOOLS) not in sys.path:
    sys.path.insert(0, str(XB1_TOOLS))

import dxbc_inspect  # noqa: E402
import fxb_parser  # noqa: E402
import swatchbin_lut  # noqa: E402
import xb1_static_parity  # noqa: E402


def _build_synthetic_dxbc_sm5(
    *,
    stage: str = "ps",
    cb_name: str = "AtmosphericResourceBuffer",
    var_name: str = "ResourceSunDirection",
    srv_name: str = "g_CloudShadow",
    sampler_name: str = "g_LinearSampler",
) -> bytes:
    """Construct a valid minimal SM5.0 DXBC container with RDEF (RD11), ISGN, OSGN, STAT, SHEX."""
    rdef_stage_map = {"ps": 0xFFFF, "vs": 0xFFFE, "cs": 0x4353, "gs": 0x4753}
    shex_stage_map = {"ps": 0, "vs": 1, "gs": 2, "hs": 3, "ds": 4, "cs": 5}

    # --- RDEF chunk (RD11 header = 60 B) ---
    rdef = bytearray(60)
    # String table appended later; reserve tables first:
    # 1 CB (24 B) @ 60, 1 var (40 B) @ 84, 1 type (36 B) @ 124, 3 RBs (3*32=96 B) @ 160
    cb_off = 60
    var_off = cb_off + 24
    type_off = var_off + 40
    rb_off = type_off + 36
    str_start = rb_off + 3 * 32
    rdef.extend(bytes(str_start - 60))

    def add_rdef_str(s: str) -> int:
        off = len(rdef)
        rdef.extend(s.encode("ascii") + b"\x00")
        return off

    creator_off = add_rdef_str("CleanRoom-UnitTest-Compiler")
    cb_name_off = add_rdef_str(cb_name)
    var_name_off = add_rdef_str(var_name)
    srv_name_off = add_rdef_str(srv_name)
    smp_name_off = add_rdef_str(sampler_name)

    # Header (28 B) + RD11 (32 B)
    struct.pack_into(
        "<4IBBHII4s7I",
        rdef,
        0,
        1,
        cb_off,
        3,
        rb_off,
        0,
        5,
        rdef_stage_map[stage],
        0,
        creator_off,
        b"RD11",
        60,
        24,
        32,
        40,
        36,
        12,
        0,
    )
    # Constant buffer (24 B): name, var_count=1, var_off, size=64, flags=0, type=0 (cbuffer)
    struct.pack_into("<6I", rdef, cb_off, cb_name_off, 1, var_off, 64, 0, 0)
    # Variable (40 B): name, start_offset=32, size=16, flags=2(USED), type_off, def=0, tex/smp=0
    struct.pack_into("<10I", rdef, var_off, var_name_off, 32, 16, 2, type_off, 0, 0xFFFFFFFF, 0, 0xFFFFFFFF, 0)
    # Type (36 B): vector(1), float(3), rows=1, cols=4, elements=0, members=0
    struct.pack_into("<HHHHHHI", rdef, type_off, 1, 3, 1, 4, 0, 0, 0)
    # Resource bindings (3 x 32 B): cbuffer b0, texture t4 (2D float), sampler s2
    struct.pack_into("<8I", rdef, rb_off + 0, cb_name_off, 0, 0, 0, 0, 0, 1, 0)
    struct.pack_into("<8I", rdef, rb_off + 32, srv_name_off, 2, 5, 4, 0, 4, 1, 0)
    struct.pack_into("<8I", rdef, rb_off + 64, smp_name_off, 3, 0, 0, 0, 2, 1, 0)

    # --- ISGN / OSGN ---
    def make_sig(sem: str, sys_val: int, reg: int) -> bytes:
        s = bytearray(8 + 24)
        noff = len(s)
        s.extend(sem.encode("ascii") + b"\x00")
        struct.pack_into("<2I", s, 0, 1, 8)
        struct.pack_into("<5IBBH", s, 8, noff, 0, sys_val, 3, reg, 0xF, 0xF, 0)
        return bytes(s)

    isgn = make_sig("SV_POSITION", 1, 0)
    osgn = make_sig("SV_TARGET", 64, 0)

    # --- STAT (37 dwords = 148 B) ---
    stat_vals = [0] * 37
    stat_vals[0] = 27  # instruction_count
    stat_vals[1] = 4   # temp_register_count
    stat_vals[14] = 2  # texture_normal_instructions
    stat = struct.pack("<37I", *stat_vals)

    # --- SHEX ---
    ver_tok = (shex_stage_map[stage] << 16) | (5 << 4) | 0
    shex = struct.pack("<4I", ver_tok, 4, 0x0100003E, 0x00000000)  # ret token

    chunks = [("RDEF", bytes(rdef)), ("ISGN", isgn), ("OSGN", osgn), ("STAT", stat), ("SHEX", shex)]
    hdr_sz = 32 + 4 * len(chunks)
    offsets = []
    body = bytearray()
    for tag, payload in chunks:
        offsets.append(hdr_sz + len(body))
        body.extend(tag.encode("ascii"))
        body.extend(struct.pack("<I", len(payload)))
        body.extend(payload)
    total_sz = hdr_sz + len(body)
    out = bytearray(b"DXBC")
    out.extend(hashlib.md5(bytes(body)).digest())
    out.extend(struct.pack("<3I", 1, total_sz, len(chunks)))
    for off in offsets:
        out.extend(struct.pack("<I", off))
    out.extend(body)
    return bytes(out)


class DxbcInspectTests(unittest.TestCase):
    def test_parse_sm5_dxbc_rdef_isgn_osgn_stat_shex(self):
        raw = _build_synthetic_dxbc_sm5(stage="ps")
        parsed = dxbc_inspect.parse_dxbc_bytes(raw, source_name="test.pc.pso")
        self.assertEqual(parsed["stage"], "ps")
        self.assertEqual(parsed["target"], "ps_5_0")
        self.assertEqual(len(parsed["cbuffers"]), 1)
        cb = parsed["cbuffers"][0]
        self.assertEqual(cb["name"], "AtmosphericResourceBuffer")
        self.assertEqual(cb["size"], 64)
        self.assertEqual(cb["variables"][0]["name"], "ResourceSunDirection")
        self.assertEqual(cb["variables"][0]["offset"], 32)
        self.assertEqual(cb["variables"][0]["hlsl_type"], "float4")
        self.assertEqual(parsed["srvs"][0]["name"], "g_CloudShadow")
        self.assertEqual(parsed["srvs"][0]["bind_point"], 4)
        self.assertEqual(parsed["samplers"][0]["name"], "g_LinearSampler")
        self.assertEqual(parsed["samplers"][0]["bind_point"], 2)
        self.assertEqual(parsed["isgn"][0]["semantic"], "SV_POSITION")
        self.assertEqual(parsed["osgn"][0]["semantic"], "SV_TARGET")
        self.assertEqual(parsed["stat"]["instruction_count"], 27)
        self.assertEqual(len(parsed["shex_sha256"]), 64)

    def test_scan_exe_and_shaders_zip(self):
        b_ps = _build_synthetic_dxbc_sm5(stage="ps")
        b_cs = _build_synthetic_dxbc_sm5(stage="cs", cb_name="CompositeCB", var_name="BlendWeights")
        # Include a false-positive "DXBC" noise sequence that must be rejected cleanly
        fake_exe = b"\x00" * 64 + b"DXBC\x00\x00\x00\x00bad!" + b_ps + b"\xCC" * 16 + b_cs + b"\x00" * 32
        with tempfile.TemporaryDirectory(prefix="xb1_dxbc_test_") as tmp:
            exe_p = Path(tmp) / "fake.exe"
            exe_p.write_bytes(fake_exe)
            rep = dxbc_inspect.scan_exe_dxbc_blobs(exe_p)
            self.assertEqual(rep["blob_count"], 2)
            self.assertEqual(rep["stage_counts"], {"cs": 1, "ps": 1})
            self.assertEqual(rep["blobs"][0]["blob_id"], "blob_000")
            self.assertEqual(rep["blobs"][1]["blob_id"], "blob_001")

            zip_p = Path(tmp) / "Shaders.zip"
            with zipfile.ZipFile(zip_p, "w") as zf:
                zf.writestr("PG/diff1norm1_road.pc.pso", b"\x01\x02\x03\x04" + b_ps)
                zf.writestr("PG/diff1norm1_road.pc.vso", _build_synthetic_dxbc_sm5(stage="vs"))
                zf.writestr("readme.txt", "ignored")
            zrep = dxbc_inspect.scan_shaders_zip(zip_p)
            self.assertEqual(zrep["shader_count"], 2)
            self.assertEqual(zrep["error_count"], 0)
            self.assertEqual(zrep["stage_counts"], {"ps": 1, "vs": 1})


class FxbParserTests(unittest.TestCase):
    def test_synthetic_fxb_parse_and_evaluate(self):
        raw = fxb_parser.build_synthetic_fxb(
            "TimeOfDay",
            float_params={
                "Atmosphere.MieScatter": [(0.0, 0.10), (0.5, 0.30), (1.0, 0.10)],
                "Misc.VegetationTranslucency": [(0.0, 0.20), (1.0, 0.20)],
            },
            color_params={
                "Sun.Colour": [(0.0, 0.0, 0.0, 0.2, 1.0), (0.5, 1.0, 0.8, 0.6, 1.0), (1.0, 0.0, 0.0, 0.2, 1.0)],
            },
            presets={
                "Clear": {"Atmosphere.MieScatter": [(0.0, 0.05), (0.5, 0.21), (1.0, 0.05)]},
                "Storm1": {"Atmosphere.MieScatter": [(0.0, 0.40), (0.5, 0.52), (1.0, 0.40)]},
            },
        )
        bank = fxb_parser.parse_fxb_bytes(raw)
        self.assertEqual(bank.root_name, "TimeOfDay")
        self.assertEqual(bank.version, 0x5208)
        self.assertEqual(bank.platform, "XOne")
        self.assertEqual(bank.param_count, 3)

        noon_clear = bank.evaluate(12.0, "Clear")
        self.assertAlmostEqual(noon_clear["Atmosphere.MieScatter"], 0.21, places=5)
        self.assertAlmostEqual(noon_clear["Misc.VegetationTranslucency"], 0.20, places=5)
        self.assertAlmostEqual(noon_clear["Sun.Colour"][0], 1.0, places=2)

        noon_storm = bank.evaluate(12.0, "Storm1")
        self.assertAlmostEqual(noon_storm["Atmosphere.MieScatter"], 0.52, places=5)

        dawn_clear = bank.evaluate(6.0, "Clear")
        self.assertAlmostEqual(dawn_clear["Atmosphere.MieScatter"], 0.13, places=5)

    def test_cubic_spline_curve_evaluation(self):
        # Continuous 2-segment cubic: seg0 [0..0.5] = 2*t + 1, seg1 [0.5..1.0] = -2*(t-0.5) + 2
        c = fxb_parser.FloatCurve(1, ((0.5, 0.0, 0.0, 2.0, 1.0), (1.0, 0.0, 0.0, -2.0, 2.0)))
        self.assertAlmostEqual(c.evaluate(0.0), 1.0, places=6)
        self.assertAlmostEqual(c.evaluate(0.25), 1.5, places=6)
        self.assertAlmostEqual(c.evaluate(0.5), 2.0, places=6)
        self.assertAlmostEqual(c.evaluate(0.75), 1.5, places=6)
        self.assertAlmostEqual(c.evaluate(1.0), 1.0, places=6)


class SwatchbinLutTests(unittest.TestCase):
    def _make_identity_lut(self) -> np.ndarray:
        grid = np.linspace(0, 255, 16, dtype=np.uint8)
        lut = np.zeros((16, 16, 16, 4), dtype=np.uint8)
        for z in range(16):
            for y in range(16):
                for x in range(16):
                    lut[z, y, x] = (grid[x], grid[y], grid[z], 255)
        return lut

    def test_gcn_1d_thin_roundtrip_and_swatchbin_parse(self):
        ident = self._make_identity_lut()
        raw = swatchbin_lut.make_synthetic_swatchbin_lut(ident, bgra=False)
        self.assertEqual(len(raw), 20307)
        decoded, meta = swatchbin_lut.parse_swatchbin_lut(raw, source_name="identity.swatchbin")
        np.testing.assert_array_equal(decoded, ident)
        self.assertAlmostEqual(meta["diagnostics"]["delta_r_along_x"], 1.0, places=4)
        self.assertAlmostEqual(meta["diagnostics"]["delta_g_along_y"], 1.0, places=4)
        self.assertAlmostEqual(meta["diagnostics"]["delta_b_along_z"], 1.0, places=4)

        # Also verify BGRA auto-swizzle detection
        raw_bgra = swatchbin_lut.make_synthetic_swatchbin_lut(ident, bgra=True)
        decoded_bgra, meta_bgra = swatchbin_lut.parse_swatchbin_lut(raw_bgra, source_name="bgra.swatchbin")
        np.testing.assert_array_equal(decoded_bgra, ident)
        self.assertEqual(meta_bgra["channel_order"], "bgra8_swizzled_to_rgba8")

    def test_8lut_trilinear_blend_and_3d_sample(self):
        # Construct 8 constant LUTs encoding corner weights 0..7 in R channel
        luts = [np.full((16, 16, 16, 4), float(i) / 7.0, dtype=np.float32) for i in range(8)]
        # Verify exact corner match for (zone=1, weather=1, night=1) -> index 7
        c7 = swatchbin_lut.blend_8_luts_trilinear(luts, 1.0, 1.0, 1.0)
        self.assertAlmostEqual(float(c7[0, 0, 0, 0]), 1.0, places=5)
        # Verify exact midpoint average (0+1+...+7)/(8*7) = 0.5
        mid = swatchbin_lut.blend_8_luts_trilinear(luts, 0.5, 0.5, 0.5)
        self.assertAlmostEqual(float(mid[8, 8, 8, 0]), 0.5, places=5)

        ident = self._make_identity_lut()
        sample = swatchbin_lut.sample_lut_trilinear(ident, np.array([[0.25, 0.5, 0.75]], dtype=np.float32))
        np.testing.assert_allclose(sample[0], [0.25, 0.5, 0.75], atol=1.0 / 255.0)


class StaticParityNegativeControlsTests(unittest.TestCase):
    def _create_clean_mini_repo(self, root: Path) -> None:
        (root / "apps" / "carview" / "render").mkdir(parents=True)
        (root / "apps" / "carview" / "shaders" / "world_families").mkdir(parents=True)
        (root / "libs").mkdir(parents=True)
        (root / "tests").mkdir(parents=True)

        (root / "apps" / "carview" / "render" / "showroom_frame_ubo.h").write_text(
            "struct ShowroomFrame {\n"
            "  float nextgen_ibl_params[4] = {}; // x max_cube_in_shadow, y veg_sss, z rt_refl, w spec_aa_k_grad\n"
            "};\n",
            encoding="utf-8",
        )
        (root / "apps" / "carview" / "render" / "nextgen_frame_sync.cpp").write_text(
            "void pack_nextgen(ShowroomFrame& f) {\n"
            "  f.nextgen_ibl_params[0] = 0.22f;\n"
            "  f.nextgen_ibl_params[1] = 0.20f;\n"
            "  f.nextgen_ibl_params[2] = 0.85f;\n"
            "  f.nextgen_ibl_params[3] = 1.00f;\n"
            "}\n",
            encoding="utf-8",
        )
        (root / "apps" / "carview" / "render" / "nextgen_pbr_math.cpp").write_text(
            "float live_pbr_helper(float x) { return x * 0.5f; }\n",
            encoding="utf-8",
        )
        (root / "apps" / "carview" / "showroom_draw.cpp").write_text(
            "void draw_frame(ShowroomFrame& f) {\n"
            "  pack_nextgen(f);\n"
            "  float y = live_pbr_helper(1.0f);\n"
            "}\n",
            encoding="utf-8",
        )
        (root / "apps" / "carview" / "shaders" / "world_families" / "world_pbr_xb1.glsl").write_text(
            "vec3 xb1_clamp_shadowed_ibl(vec3 env_rgb, float shadow_vis, float max_in_shadow) { return env_rgb; }\n"
            "vec3 xb1_foliage_backlit_sss(vec3 alb, vec3 n, vec3 l, vec3 sc, float sh, float s_trans) { return alb; }\n"
            "float xb1_grad_spec_aa(float gloss, vec3 n_world, float k_grad) { return gloss; }\n",
            encoding="utf-8",
        )
        (root / "apps" / "carview" / "shaders" / "world_families" / "road.glsl").write_text(
            "void shade_road() {\n"
            "  vec3 r = xb1_clamp_shadowed_ibl(env, sh, frame.nextgen_ibl_params.x);\n"
            "  vec3 s = xb1_foliage_backlit_sss(a, n, l, sc, sh, frame.nextgen_ibl_params.y);\n"
            "  float rt = frame.nextgen_ibl_params.z;\n"
            "  float g = xb1_grad_spec_aa(0.5, n, frame.nextgen_ibl_params.w);\n"
            "}\n",
            encoding="utf-8",
        )

    def test_nc_s1_dead_cpp_mirror_detection(self):
        """NC-S1: Dead tested C++ mirror function in nextgen_pbr_math.cpp MUST fail ST-1 naming the symbol."""
        with tempfile.TemporaryDirectory(prefix="xb1_ncs1_") as tmp:
            root = Path(tmp)
            self._create_clean_mini_repo(root)
            clean_rep = xb1_static_parity.audit_st1_reachability_and_ubo(root)
            self.assertTrue(clean_rep["passed"], clean_rep)

            # Inject dead mirror function called only by tests/
            pbr_cpp = root / "apps" / "carview" / "render" / "nextgen_pbr_math.cpp"
            pbr_cpp.write_text(
                pbr_cpp.read_text(encoding="utf-8") + "\nfloat dead_fake_mirror_eval(float x) { return x; }\n",
                encoding="utf-8",
            )
            (root / "tests" / "fake_test.cpp").write_text("void t() { dead_fake_mirror_eval(1.0f); }\n", encoding="utf-8")
            bad_rep = xb1_static_parity.audit_st1_reachability_and_ubo(root)
            self.assertFalse(bad_rep["passed"])
            dead_syms = {d["symbol"]: d for d in bad_rep["dead_functions"]}
            self.assertIn("dead_fake_mirror_eval", dead_syms)
            self.assertTrue(dead_syms["dead_fake_mirror_eval"]["tested_only_theater"])

    def test_nc_s1_st1_test_hook_accepts_telemetry_and_rejects_eval_mirror(self):
        """NC-S1+: `// ST1-TEST-HOOK:` exempts non-math telemetry hooks ONLY and MUST reject `eval_*` mirrors."""
        with tempfile.TemporaryDirectory(prefix="xb1_ncs1_hook_") as tmp:
            root = Path(tmp)
            self._create_clean_mini_repo(root)
            weather_cpp = root / "apps" / "carview" / "render" / "weather_state.cpp"
            weather_cpp.write_text(
                "// ST1-TEST-HOOK: lifecycle telemetry getter\n"
                "size_t query_weather_owner_count() { return 0u; }\n",
                encoding="utf-8",
            )
            (root / "tests" / "telemetry_test.cpp").write_text(
                "void t() { (void)query_weather_owner_count(); }\n", encoding="utf-8"
            )
            ok_rep = xb1_static_parity.audit_st1_reachability_and_ubo(root)
            self.assertTrue(ok_rep["passed"], ok_rep)
            self.assertEqual(ok_rep["dead_function_count"], 0)
            self.assertEqual([h["short_name"] for h in ok_rep["annotated_test_hooks"]], ["query_weather_owner_count"])

            # Negative control: tagging an `eval_*` shader mirror with `// ST1-TEST-HOOK:` MUST STILL FAIL ST-1!
            weather_cpp.write_text(
                weather_cpp.read_text(encoding="utf-8")
                + "\n// ST1-TEST-HOOK: attempted bypass on shader mirror\n"
                + "float eval_xb1_fake_wetness(float x) { return x; }\n",
                encoding="utf-8",
            )
            bad_rep = xb1_static_parity.audit_st1_reachability_and_ubo(root)
            self.assertFalse(bad_rep["passed"])
            dead_syms = {d["short_name"]: d for d in bad_rep["dead_functions"]}
            self.assertIn("eval_xb1_fake_wetness", dead_syms)
            self.assertTrue(dead_syms["eval_xb1_fake_wetness"].get("rejected_test_hook_tag"))

    def test_st3_dynamicpost_presets_bloom_and_clouds_xml_with_negative_controls(self):
        """ST-3 XML: Validate dynamicpost/Presets.xml, AnthemTrackSettings.xml bloom, and Sky.zip/CloudDefinitions.xml + NCs."""
        with tempfile.TemporaryDirectory(prefix="xb1_st3_xml_") as tmp:
            root = Path(tmp) / "repo"
            mount = Path(tmp) / "mount"
            rdir = root / "apps" / "carview" / "render"
            rdir.mkdir(parents=True)
            (mount / "media" / "dynamicpost").mkdir(parents=True)
            (mount / "media" / "tracks").mkdir(parents=True)

            (mount / "media" / "dynamicpost" / "Presets.xml").write_text(
                "<DynamicPost>\n"
                '  <Tonemap Name="defaultDryDayTonemap">\n'
                "    <Main>\n"
                '      <Exposure Key_ExtraDark="0" Key_Dark="18" Key_Light="85" Key_ExtraLight="160" '
                'Exp_ExtraDark="3.0" Exp_Dark="1.9" Exp_Light="1.0" Exp_ExtraLight="0.6"/>\n'
                '      <Filmic white="10.999998" shoulderStrength="0.300999" linearStrength="0.1" '
                'linearAngle="0.2" toeStrength="0.2" toeNumerator="0.001" toeDenominator="0.300001" exposure="0.0"/>\n'
                "    </Main>\n"
                "    <Cockpit>\n"
                '      <Exposure Key_ExtraDark="0" Key_Dark="7" Key_Light="35" Key_ExtraLight="101" '
                'Exp_ExtraDark="3.17" Exp_Dark="1.9" Exp_Light="1.0" Exp_ExtraLight="0.6"/>\n'
                '      <Filmic white="5.5" shoulderStrength="0.2" linearStrength="0.15" '
                'linearAngle="0.2" toeStrength="0.2" toeNumerator="0.01" toeDenominator="0.26" exposure="0.0"/>\n'
                "    </Cockpit>\n"
                "  </Tonemap>\n"
                '  <Tonemap Name="defaultDryNightTonemap">\n'
                '    <Cockpit><Filmic toeDenominator="0.18"/></Cockpit>\n'
                "  </Tonemap>\n"
                "</DynamicPost>\n",
                encoding="utf-8",
            )
            (mount / "media" / "tracks" / "AnthemTrackSettings.xml").write_text(
                "<TrackSettings>\n"
                '  <bloomPersist value="0.0"/>\n'
                '  <bloomCutoff value="0.9"/>\n'
                '  <bloomScale value="0.6"/>\n'
                '  <bloomPersist value="4.0"/>\n'
                '  <bloomWeights x="1.7" y="0.7" z="4.0" w="1.0"/>\n'
                "</TrackSettings>\n",
                encoding="utf-8",
            )
            with zipfile.ZipFile(mount / "media" / "Sky.zip", "w") as zf:
                zf.writestr(
                    "CloudDefinitions.xml",
                    "<CloudDefinitions>\n"
                    '  <CloudLayer name="Cirrus" todParams="CirrusTOD" speed="0.2" renderOrder="0"/>\n'
                    '  <CloudLayer name="Summer" todParams="SummerTOD" speed="0.3" renderOrder="1"/>\n'
                    '  <CloudLayer name="Threatening" todParams="ThreateningTOD" speed="1" renderOrder="2"/>\n'
                    '  <CloudLayer name="Stormy" todParams="StormyTOD" speed="0.7" renderOrder="3"/>\n'
                    "</CloudDefinitions>\n",
                )

            lut_cpp = rdir / "xb1_lut8_grading_pass.cpp"
            lut_cpp.write_text(
                "Xb1ExposureProfile xb1_exposure_profile(bool is_cockpit, bool is_night) {\n"
                "  Xb1ExposureProfile p{};\n"
                "  if (is_cockpit) {\n"
                "    p.hable[0] = 0.20f; p.hable[1] = 0.15f; p.hable[2] = 0.20f;\n"
                "    p.hable[3] = 0.20f; p.hable[4] = 0.01f; p.hable[5] = is_night ? 0.18f : 0.26f;\n"
                "    p.white = 5.5f; p.exposure = 0.0f;\n"
                "    p.exp_keys[0] = 0.0f; p.exp_keys[1] = 7.0f; p.exp_keys[2] = 35.0f; p.exp_keys[3] = 101.0f;\n"
                "    p.exp_ev[0] = 3.17f; p.exp_ev[1] = 1.9f; p.exp_ev[2] = 1.0f; p.exp_ev[3] = 0.6f;\n"
                "  } else {\n"
                "    p.hable[0] = 0.301f; p.hable[1] = 0.10f; p.hable[2] = 0.20f;\n"
                "    p.hable[3] = 0.20f; p.hable[4] = 0.001f; p.hable[5] = 0.30f;\n"
                "    p.white = 11.0f; p.exposure = 0.0f;\n"
                "    p.exp_keys[0] = 0.0f; p.exp_keys[1] = 18.0f; p.exp_keys[2] = 85.0f; p.exp_keys[3] = 160.0f;\n"
                "    p.exp_ev[0] = 3.0f; p.exp_ev[1] = 1.9f; p.exp_ev[2] = 1.0f; p.exp_ev[3] = 0.6f;\n"
                "  }\n"
                "  return p;\n"
                "}\n",
                encoding="utf-8",
            )
            bloom_h = rdir / "xb1_bloom_pass.h"
            bloom_h.write_text(
                "struct Xb1BloomParams {\n"
                "  float small_cutoff = 0.9f;\n"
                "  float small_cap = 1.0f;\n"
                "  float small_scale = 0.6f;\n"
                "  float large_cutoff = 4.0f;\n"
                "  float large_cap = 4.0f;\n"
                "  float large_spread = 0.7f;\n"
                "  float large_scale = 1.7f;\n"
                "};\n",
                encoding="utf-8",
            )
            sky_cpp = rdir / "xb1_sky_pass.cpp"
            sky_cpp.write_text(
                "void pack() {\n"
                "  u.cloud_speeds[0] = std::fmod(p.real_time_sec * 0.2f * 0.002f, 1.0f);\n"
                "  u.cloud_speeds[1] = std::fmod(p.real_time_sec * 0.3f * 0.002f, 1.0f);\n"
                "  u.cloud_speeds[2] = std::fmod(p.real_time_sec * 1.0f * 0.002f, 1.0f);\n"
                "  u.cloud_speeds[3] = std::fmod(p.real_time_sec * 0.7f * 0.002f, 1.0f);\n"
                "}\n",
                encoding="utf-8",
            )

            dp_ok = xb1_static_parity.audit_st3_dynamicpost_and_bloom_xml(mount, repo_root=root)
            self.assertTrue(dp_ok["passed"], dp_ok)
            cd_ok = xb1_static_parity.audit_st3_cloud_definitions_xml(mount, repo_root=root)
            self.assertTrue(cd_ok["passed"], cd_ok)

            # Negative control 1: perturb Cockpit white + Main Key_Light + Bloom LargeBlurCutoff
            lut_cpp.write_text(
                lut_cpp.read_text(encoding="utf-8")
                .replace("p.white = 5.5f;", "p.white = 4.0f;")
                .replace("p.exp_keys[2] = 85.0f;", "p.exp_keys[2] = 50.0f;"),
                encoding="utf-8",
            )
            bloom_h.write_text(
                bloom_h.read_text(encoding="utf-8").replace("large_cutoff = 4.0f;", "large_cutoff = 2.0f;"),
                encoding="utf-8",
            )
            dp_bad = xb1_static_parity.audit_st3_dynamicpost_and_bloom_xml(mount, repo_root=root)
            self.assertFalse(dp_bad["passed"])
            bad_keys = {d["key"] for d in dp_bad["drifts"]}
            self.assertIn("Cockpit.Filmic.white", bad_keys)
            self.assertIn("Main.Exposure.Key_Light", bad_keys)
            self.assertIn("Bloom.LargeBlurCutoff", bad_keys)

            # Negative control 2: perturb CloudLayer[2] Threatening speed
            sky_cpp.write_text(
                sky_cpp.read_text(encoding="utf-8").replace("* 1.0f *", "* 0.5f *"),
                encoding="utf-8",
            )
            cd_bad = xb1_static_parity.audit_st3_cloud_definitions_xml(mount, repo_root=root)
            self.assertFalse(cd_bad["passed"])
            self.assertEqual([d["key"] for d in cd_bad["drifts"]], ["CloudLayer[2].Threatening.speed"])

    def test_nc_s2_unread_ubo_slot_detection(self):
        """NC-S2: Packed Next-Gen UBO float never read in GLSL MUST fail ST-1 naming the slot."""
        with tempfile.TemporaryDirectory(prefix="xb1_ncs2_") as tmp:
            root = Path(tmp)
            self._create_clean_mini_repo(root)
            road = root / "apps" / "carview" / "shaders" / "world_families" / "road.glsl"
            # Remove read of nextgen_ibl_params.z (reproducing live rt_refl unread bug)
            road.write_text(road.read_text(encoding="utf-8").replace("frame.nextgen_ibl_params.z", "0.0"), encoding="utf-8")
            bad_rep = xb1_static_parity.audit_st1_reachability_and_ubo(root)
            self.assertFalse(bad_rep["passed"])
            unread_slots = {u["slot"] for u in bad_rep["unread_ubo_slots"]}
            self.assertIn("nextgen_ibl_params.z", unread_slots)

    def test_nc_s3_swapped_ubo_component_detection(self):
        """NC-S3: Passing .y (veg_sss) into xb1_grad_spec_aa(..., k_grad) MUST fail ST-2 naming callsite & component."""
        with tempfile.TemporaryDirectory(prefix="xb1_ncs3_") as tmp:
            root = Path(tmp)
            self._create_clean_mini_repo(root)
            clean_st2 = xb1_static_parity.audit_st2_ubo_semantic_bindings(root)
            self.assertTrue(clean_st2["passed"], clean_st2)

            road = root / "apps" / "carview" / "shaders" / "world_families" / "road.glsl"
            road.write_text(
                road.read_text(encoding="utf-8").replace(
                    "xb1_grad_spec_aa(0.5, n, frame.nextgen_ibl_params.w)",
                    "xb1_grad_spec_aa(0.5, n, max(frame.nextgen_ibl_params.y, 0.5))",
                ),
                encoding="utf-8",
            )
            bad_st2 = xb1_static_parity.audit_st2_ubo_semantic_bindings(root)
            self.assertFalse(bad_st2["passed"])
            self.assertEqual(bad_st2["mismatch_count"], 1)
            mm = bad_st2["mismatches"][0]
            self.assertEqual(mm["callee"], "xb1_grad_spec_aa")
            self.assertEqual(mm["param_name"], "k_grad")
            self.assertEqual(mm["ubo_slot"], "nextgen_ibl_params.y")
            self.assertEqual(mm["ubo_semantic"], "veg_sss")

    def test_nc_s8_fxb_curve_drift_injection(self):
        """NC-S8: Perturbing Atmosphere.MieScatter (+15%) and Misc.VegetationTranslucency (+0.05) MUST fail ST-3."""
        raw = fxb_parser.build_synthetic_fxb(
            "TimeOfDay",
            float_params={
                "Atmosphere.MieScatter": [(0.0, 0.21), (1.0, 0.21)],
                "Misc.VegetationTranslucency": [(0.0, 0.20), (1.0, 0.20)],
            },
            presets={
                "Clear": {
                    "Atmosphere.MieScatter": [(0.0, 0.21), (1.0, 0.21)],
                    "Misc.VegetationTranslucency": [(0.0, 0.20), (1.0, 0.20)],
                },
            },
        )
        bank = fxb_parser.parse_fxb_bytes(raw)
        ok_rep = xb1_static_parity.compare_curve_values(
            bank,
            lambda tod, preset: bank.evaluate(tod, preset),
            presets=("Clear",),
        )
        self.assertTrue(ok_rep["passed"], ok_rep)

        def drifted_eval(tod: float, preset: str):
            vals = bank.evaluate(tod, preset)
            vals["Atmosphere.MieScatter"] *= 1.15
            vals["Misc.VegetationTranslucency"] += 0.05
            return vals

        bad_rep = xb1_static_parity.compare_curve_values(bank, drifted_eval, presets=("Clear",))
        self.assertFalse(bad_rep["passed"])
        drifted_keys = {d["key"] for d in bad_rep["worst_drifts_by_key"]}
        self.assertIn("Atmosphere.MieScatter", drifted_keys)
        self.assertIn("Misc.VegetationTranslucency", drifted_keys)

    def test_st3_xb1_sky_pass_curve_extractor_and_drift_detection(self):
        """ST-3 Slice 2: Validate xb1_sky_pass.cpp PresetCurves extractor + knot & 48h coarse-knot negative controls."""
        # Build synthetic TimeOfDay.fxb with a sharp dawn ramp between 4h (0.0) -> 5h (1.0) -> 12h (1.0)
        raw_tod = fxb_parser.build_synthetic_fxb(
            "TimeOfDay",
            float_params={
                "Atmosphere.SunIntensity": [(0.0, 0.0), (0.5, 30.0), (1.0, 0.0)],
                "Atmosphere.RayleighScatter": [(0.0, 0.1), (0.5, 0.2), (1.0, 0.1)],
                "Atmosphere.MieScatter": [(0.0, 0.05), (0.5, 0.02), (1.0, 0.05)],
            },
            presets={
                "Clear": {
                    "Atmosphere.SunIntensity": [(0.0, 0.0), (0.5, 30.0), (1.0, 0.0)],
                    "Atmosphere.RayleighScatter": [(0.0, 0.1), (0.5, 0.2), (1.0, 0.1)],
                    "Atmosphere.MieScatter": [(0.0, 0.05), (0.5, 0.02), (1.0, 0.05)],
                },
                "Threatening": {
                    "Atmosphere.SunIntensity": [(0.0, 0.0), (0.5, 20.0), (1.0, 0.0)],
                    "Atmosphere.RayleighScatter": [(0.0, 0.1), (0.5, 0.25), (1.0, 0.1)],
                    "Atmosphere.MieScatter": [(0.0, 0.08), (0.5, 0.04), (1.0, 0.08)],
                },
                "Storm1": {
                    "Atmosphere.SunIntensity": [(0.0, 1.0), (0.5, 11.0), (1.0, 1.0)],
                    "Atmosphere.RayleighScatter": [(0.0, 0.5), (0.5, 0.8), (1.0, 0.5)],
                    "Atmosphere.MieScatter": [(0.0, 0.2), (0.5, 0.5), (1.0, 0.2)],
                },
                "Storm3": {
                    "Atmosphere.SunIntensity": [(0.0, 1.0), (0.5, 2.5), (1.0, 1.0)],
                    "Atmosphere.RayleighScatter": [(0.0, 0.15), (0.5, 0.15), (1.0, 0.15)],
                    "Atmosphere.MieScatter": [(0.0, 0.2), (0.5, 0.5), (1.0, 0.2)],
                },
            },
        )
        bank = fxb_parser.parse_fxb_bytes(raw_tod)

        with tempfile.TemporaryDirectory(prefix="xb1_st3_sky_") as tmp:
            root = Path(tmp)
            rdir = root / "apps" / "carview" / "render"
            rdir.mkdir(parents=True)
            sky_cpp = rdir / "xb1_sky_pass.cpp"
            sky_cpp.write_text(
                "constexpr int kKnots = 3;\n"
                "constexpr float kHours[kKnots] = {0.0f, 12.0f, 24.0f};\n"
                "struct PresetCurves {\n"
                "  float sun_int[kKnots];\n"
                "  float r_scat[kKnots];\n"
                "  float m_scat[kKnots];\n"
                "  float cloud_darken;\n"
                "};\n"
                "constexpr PresetCurves kClearCurves = {\n"
                "  {0.0f, 30.0f, 0.0f},\n"
                "  {0.1f, 0.2f, 0.1f},\n"
                "  {0.05f, 0.02f, 0.05f},\n"
                "  1.0f,\n"
                "};\n"
                "constexpr PresetCurves kThreatCurves = {\n"
                "  {0.0f, 20.0f, 0.0f},\n"
                "  {0.1f, 0.25f, 0.1f},\n"
                "  {0.08f, 0.04f, 0.08f},\n"
                "  0.72f,\n"
                "};\n"
                "constexpr PresetCurves kStorm1Curves = {\n"
                "  {1.0f, 11.0f, 1.0f},\n"
                "  {0.5f, 0.8f, 0.5f},\n"
                "  {0.2f, 0.5f, 0.2f},\n"
                "  0.58f,\n"
                "};\n"
                "constexpr PresetCurves kStorm3Curves = {\n"
                "  {1.0f, 2.5f, 1.0f},\n"
                "  {0.15f, 0.15f, 0.15f},\n"
                "  {0.2f, 0.5f, 0.2f},\n"
                "  0.38f,\n"
                "};\n",
                encoding="utf-8",
            )
            extracted = xb1_static_parity.extract_xb1_sky_pass_curves(root)
            self.assertIsNotNone(extracted)
            keys = ("Atmosphere.SunIntensity", "Atmosphere.RayleighScatter", "Atmosphere.MieScatter")
            ok_rep = xb1_static_parity.compare_curve_values(
                bank, extracted["eval_fn"], keys=keys, require_all_keys=True
            )
            self.assertTrue(ok_rep["passed"], ok_rep)

            # Negative control: perturb kClearCurves Atmosphere.MieScatter noon knot (+0.02)
            sky_cpp.write_text(
                sky_cpp.read_text(encoding="utf-8").replace("{0.05f, 0.02f, 0.05f}", "{0.05f, 0.04f, 0.05f}"),
                encoding="utf-8",
            )
            bad_ext = xb1_static_parity.extract_xb1_sky_pass_curves(root)
            bad_rep = xb1_static_parity.compare_curve_values(
                bank, bad_ext["eval_fn"], keys=keys, require_all_keys=True
            )
            self.assertFalse(bad_rep["passed"])
            self.assertEqual([d["key"] for d in bad_rep["worst_drifts_by_key"]], ["Atmosphere.MieScatter"])

    def test_st3_prefers_xb1_tod_curves_cpp_and_maps_veg_trans(self):
        """ST-3 Slice 4: Prefer xb1_tod_curves.cpp over xb1_sky_pass.cpp and validate per-preset veg_trans."""
        raw_tod = fxb_parser.build_synthetic_fxb(
            "TimeOfDay",
            float_params={
                "Atmosphere.SunIntensity": [(0.0, 0.0), (0.5, 30.0), (1.0, 0.0)],
                "Misc.VegetationTranslucency": [(0.0, 0.20), (1.0, 0.20)],
            },
            presets={
                "Clear": {
                    "Atmosphere.SunIntensity": [(0.0, 0.0), (0.5, 30.0), (1.0, 0.0)],
                    "Misc.VegetationTranslucency": [(0.0, 0.20), (1.0, 0.20)],
                },
                "Threatening": {
                    "Atmosphere.SunIntensity": [(0.0, 0.0), (0.5, 20.0), (1.0, 0.0)],
                    "Misc.VegetationTranslucency": [(0.0, 0.25), (1.0, 0.25)],
                },
                "Storm1": {
                    "Atmosphere.SunIntensity": [(0.0, 1.0), (0.5, 11.0), (1.0, 1.0)],
                    "Misc.VegetationTranslucency": [(0.0, 0.25), (1.0, 0.25)],
                },
                "Storm3": {
                    "Atmosphere.SunIntensity": [(0.0, 1.0), (0.5, 2.5), (1.0, 1.0)],
                    "Misc.VegetationTranslucency": [(0.0, 0.25), (1.0, 0.25)],
                },
            },
        )
        bank = fxb_parser.parse_fxb_bytes(raw_tod)

        with tempfile.TemporaryDirectory(prefix="xb1_st3_tod_curves_") as tmp:
            root = Path(tmp)
            rdir = root / "apps" / "carview" / "render"
            rdir.mkdir(parents=True)
            # Legacy sky pass without kHours/PresetCurves + static fallback in nextgen_frame_sync.cpp
            (rdir / "xb1_sky_pass.cpp").write_text("// delegates to xb1_tod_curves.cpp\n", encoding="utf-8")
            (rdir / "nextgen_frame_sync.cpp").write_text(
                "f.nextgen_ibl_params[1] = ok ? 0.20f : 0.0f;\n", encoding="utf-8"
            )
            tod_cpp = rdir / "xb1_tod_curves.cpp"
            tod_cpp.write_text(
                "constexpr int kKnots = 3;\n"
                "constexpr float kHours[kKnots] = {0.0f, 12.0f, 24.0f};\n"
                "struct PresetCurves {\n"
                "  float sun_int[kKnots];\n"
                "  float unmapped_aux[kKnots];\n"
                "  float veg_trans[kKnots];\n"
                "  float cloud_darken;\n"
                "};\n"
                "constexpr PresetCurves kClearCurves = {\n"
                "  {0.0f, 30.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.20f, 0.20f, 0.20f}, 1.0f,\n"
                "};\n"
                "constexpr PresetCurves kThreatCurves = {\n"
                "  {0.0f, 20.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.25f, 0.25f, 0.25f}, 0.72f,\n"
                "};\n"
                "constexpr PresetCurves kStorm1Curves = {\n"
                "  {1.0f, 11.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.25f, 0.25f, 0.25f}, 0.58f,\n"
                "};\n"
                "constexpr PresetCurves kStorm3Curves = {\n"
                "  {1.0f, 2.5f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.25f, 0.25f, 0.25f}, 0.38f,\n"
                "};\n",
                encoding="utf-8",
            )
            ext = xb1_static_parity.extract_xb1_sky_pass_curves(root)
            self.assertIsNotNone(ext)
            self.assertEqual(ext["source_file"], "apps/carview/render/xb1_tod_curves.cpp")
            self.assertIn("Misc.VegetationTranslucency", ext["keys"])
            keys = ("Atmosphere.SunIntensity", "Misc.VegetationTranslucency")
            ok_rep = xb1_static_parity.compare_curve_values(
                bank, ext["eval_fn"], keys=keys, require_all_keys=True
            )
            self.assertTrue(ok_rep["passed"], ok_rep)

            # Negative control: regress Storm1 veg_trans from 0.25f to 0.20f
            tod_cpp.write_text(
                tod_cpp.read_text(encoding="utf-8").replace(
                    "{1.0f, 11.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.25f, 0.25f, 0.25f}",
                    "{1.0f, 11.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.20f, 0.20f, 0.20f}",
                ),
                encoding="utf-8",
            )
            bad_ext = xb1_static_parity.extract_xb1_sky_pass_curves(root)
            bad_rep = xb1_static_parity.compare_curve_values(
                bank, bad_ext["eval_fn"], keys=keys, require_all_keys=True
            )
            self.assertFalse(bad_rep["passed"])
            self.assertEqual([d["key"] for d in bad_rep["worst_drifts_by_key"]], ["Misc.VegetationTranslucency"])

    def test_st3_weather_state_curve_extractor_and_negative_controls(self):
        """ST-3 Slice 3: Validate weather_state.cpp WeatherManager.fxb curves, cubic splines, drift & missing-key NCs."""
        raw_w = fxb_parser.build_synthetic_fxb(
            "WeatherManager",
            float_params={
                "RoadWetten.Wetness": [(0.0, 0.0), (0.5, 1.0), (1.0, 5.0)],
                "Road.Raindrops": [(0.0, 1.0), (0.5, 0.261), (1.0, 0.25)],
                "Windscreen.SweepDuration": [(0.0, 1.2), (1.0, 1.2)],
                "Windscreen.SweepDelay": [(0.0, 0.5), (1.0, 0.5)],
                "PostProcess.DryWetBlend": [(0.0, 0.0), (0.75, 0.0), (1.0, 1.0)],
                "Rain.ParticleWidth": [(0.0, 0.88), (1.0, 0.88)],
                "Wind.Intensity": [(0.0, 0.4), (1.0, 1.0)],
            },
        )
        w_bank = fxb_parser.parse_fxb_bytes(raw_w)
        keys = (
            "RoadWetten.Wetness",
            "Road.Raindrops",
            "Windscreen.SweepDuration",
            "Windscreen.SweepDelay",
            "PostProcess.DryWetBlend",
            "Rain.ParticleWidth",
            "Wind.Intensity",
        )
        u_grid = [i / 20.0 for i in range(21)]

        with tempfile.TemporaryDirectory(prefix="xb1_st3_weather_") as tmp:
            root = Path(tmp)
            rdir = root / "apps" / "carview" / "render"
            rdir.mkdir(parents=True)
            w_cpp = rdir / "weather_state.cpp"
            w_cpp.write_text(
                "struct Knot { float t; float v; };\n"
                "constexpr Knot kRoadWettenWetness[] = {{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 5.0f}};\n"
                "constexpr Knot kRoadRaindrops[] = {{0.0f, 1.0f}, {0.5f, 0.261f}, {1.0f, 0.25f}};\n"
                "constexpr float kWindscreenSweepDuration = 1.2f;\n"
                "constexpr float kWindscreenSweepDelay = 0.5f;\n"
                "// FXB: PostProcess.DryWetBlend\n"
                "constexpr Knot kCustomBlendCurve[] = {{0.0f, 0.0f}, {0.75f, 0.0f}, {1.0f, 1.0f}};\n"
                "constexpr float kRainParticleWidth = 0.88f;\n"
                "constexpr Knot kWindIntensity[] = {{0.0f, 0.4f}, {1.0f, 1.0f}};\n"
                "// Also verify 5-tuple cubic spline parsing:\n"
                "constexpr float kRoadDryingPuddles[1][5] = {{1.0f, 0.0f, 0.0f, 9.0f, 0.0f}};\n",
                encoding="utf-8",
            )
            ext = xb1_static_parity.extract_weather_state_curves(root)
            self.assertIn("RoadDrying.Puddles", ext["curves"])
            self.assertEqual(ext["curves"]["RoadDrying.Puddles"].interp_mode, 1)
            self.assertAlmostEqual(ext["curves"]["RoadDrying.Puddles"].evaluate(0.5), 4.5, places=5)

            ok_rep = xb1_static_parity.compare_curve_values(
                w_bank,
                ext["eval_fn"],
                keys=keys,
                presets=(w_bank.primary_schema_name,),
                t_norm_samples=u_grid,
                require_all_keys=True,
            )
            self.assertTrue(ok_rep["passed"], ok_rep)

            # Negative control 1: drift Road.Raindrops tail + Windscreen.SweepDuration
            w_cpp.write_text(
                w_cpp.read_text(encoding="utf-8")
                .replace("{1.0f, 0.25f}", "{1.0f, 0.0f}")
                .replace("kWindscreenSweepDuration = 1.2f", "kWindscreenSweepDuration = 1.5f"),
                encoding="utf-8",
            )
            bad_ext = xb1_static_parity.extract_weather_state_curves(root)
            bad_rep = xb1_static_parity.compare_curve_values(
                w_bank,
                bad_ext["eval_fn"],
                keys=keys,
                presets=(w_bank.primary_schema_name,),
                t_norm_samples=u_grid,
                require_all_keys=True,
            )
            self.assertFalse(bad_rep["passed"])
            drifted = {d["key"] for d in bad_rep["worst_drifts_by_key"]}
            self.assertIn("Road.Raindrops", drifted)
            self.assertIn("Windscreen.SweepDuration", drifted)

            # Negative control 2: missing key MUST NOT be silently skipped
            w_cpp.write_text(
                w_cpp.read_text(encoding="utf-8").replace(
                    "// FXB: PostProcess.DryWetBlend\nconstexpr Knot kCustomBlendCurve[] = {{0.0f, 0.0f}, {0.75f, 0.0f}, {1.0f, 1.0f}};\n",
                    "",
                ),
                encoding="utf-8",
            )
            miss_ext = xb1_static_parity.extract_weather_state_curves(root)
            miss_rep = xb1_static_parity.compare_curve_values(
                w_bank,
                miss_ext["eval_fn"],
                keys=keys,
                presets=(w_bank.primary_schema_name,),
                t_norm_samples=u_grid,
                require_all_keys=True,
            )
            self.assertFalse(miss_rep["passed"])
            self.assertIn("PostProcess.DryWetBlend", miss_rep["missing_keys"])

    def test_live_shift_engine_slice0_baseline_detects_known_bugs(self):
        """Honest live repo regression guard: ST-1 unread slots == 0, ST-2 passed == True, remaining dead mirrors tracked."""
        st1 = xb1_static_parity.audit_st1_reachability_and_ubo(REPO_ROOT)
        dead_files = {d["file"] for d in st1["dead_functions"]}
        unread_slots = {u["slot"] for u in st1["unread_ubo_slots"]}
        # Guard on remaining pre-retirement files so Slice 5 retirement passes cleanly.
        if (REPO_ROOT / "apps/carview/render/nextgen_atmo_math.cpp").is_file():
            self.assertIn("apps/carview/render/nextgen_atmo_math.cpp", dead_files)
        if (REPO_ROOT / "apps/carview/render/nextgen_pbr_math.cpp").is_file():
            self.assertIn("apps/carview/render/nextgen_pbr_math.cpp", dead_files)
        if (REPO_ROOT / "apps/carview/render/headlight_shadow_pass.cpp").is_file():
            self.assertIn("apps/carview/render/headlight_shadow_pass.cpp", dead_files)
        self.assertEqual(unread_slots, set(), st1["unread_ubo_slots"])

        st2 = xb1_static_parity.audit_st2_ubo_semantic_bindings(REPO_ROOT)
        self.assertGreater(st2["checked_bindings"], 0)
        self.assertTrue(st2["passed"], st2)


if __name__ == "__main__":
    unittest.main()
