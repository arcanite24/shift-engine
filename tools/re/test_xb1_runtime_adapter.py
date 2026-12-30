"""Unit tests for `--oracle-format d3d12_xb1` runtime parity adapter,
8 XB1 semantic ROIs, and mandatory runtime negative controls NC-R1..NC-R8
in `tools/re/runtime-parity-analyzer.py`.
"""
from __future__ import annotations

import importlib.util
import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_RE = REPO_ROOT / "tools" / "re"


def _load_analyzer():
    name = "runtime_parity_analyzer"
    if name in sys.modules:
        return sys.modules[name]
    parent = str(TOOLS_RE)
    if parent not in sys.path:
        sys.path.insert(0, parent)
    spec = importlib.util.spec_from_file_location(name, TOOLS_RE / "runtime-parity-analyzer.py")
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


rpa = _load_analyzer()


class Xb1RuntimeAdapterTests(unittest.TestCase):
    def test_eight_xb1_semantic_rois_from_mask_classes_and_spatial_fallback(self):
        h, w = 64, 64
        mask_cls = np.zeros((h, w), dtype=np.uint8)
        for idx, name in enumerate(rpa.XB1_SEMANTIC_ROIS):
            mask_cls[idx * 8 : (idx + 1) * 8, :] = rpa.XB1_SEMANTIC_ROI_IDS[name]

        rois_from_cls = rpa.build_xb1_semantic_roi_masks(h, w, mask_classes=mask_cls)
        self.assertEqual(set(rois_from_cls.keys()), set(rpa.XB1_SEMANTIC_ROIS))
        self.assertEqual(len(rois_from_cls), 8)
        for name in rpa.XB1_SEMANTIC_ROIS:
            self.assertEqual(int(np.sum(rois_from_cls[name])), 8 * w)

        # Also verify deterministic spatial/depth/HDR fallback without mask_classes.png
        depth = np.full((h, w), 30.0, dtype=np.float32)
        depth[:16, :] = 20000.0
        hdr = np.full((h, w, 3), 0.5, dtype=np.float32)
        hdr[2:10, 20:30, :] = 12.0
        rois_spatial = rpa.build_xb1_semantic_roi_masks(h, w, xb1_state={"camera_mode": 0}, depth_m=depth, hdr_rgb=hdr)
        self.assertEqual(set(rois_spatial.keys()), set(rpa.XB1_SEMANTIC_ROIS))
        for name in rpa.XB1_SEMANTIC_ROIS:
            self.assertGreater(int(np.sum(rois_spatial[name])), 0, f"Empty fallback ROI {name}")

    def test_clean_xb1_bundle_and_cli_d3d12_xb1_mode(self):
        with tempfile.TemporaryDirectory(prefix="xb1_rpa_cli_") as tmp_s:
            tmp = Path(tmp_s)
            xdir, ndir = rpa._write_clean_synthetic_xb1_pair(tmp)
            out_dir = tmp / "out"
            buf = io.StringIO()
            with redirect_stdout(buf):
                rc = rpa.main([
                    "--game", "fh2",
                    "--oracle-format", "d3d12_xb1",
                    "--bundle-dir", str(xdir),
                    "--native-bundle-dir", str(ndir),
                    "--out-dir", str(out_dir),
                ])
            self.assertEqual(rc, 0, buf.getvalue())
            ledger = json.loads((out_dir / "parity_ledger.json").read_text(encoding="utf-8"))
            self.assertTrue(ledger["overall_passed"])
            self.assertEqual(len(ledger["bundles"]), 1)
            b = ledger["bundles"][0]
            self.assertEqual(b["oracle_format"], "d3d12_xb1")
            self.assertEqual(len(b["layer4"]["visual"]["semantic_rois"]), 8)

    def test_cli_d3d12_xb1_negative_control_suite_passes_all_nc_r1_to_nc_r8(self):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = rpa.main(["--game", "fh2", "--oracle-format", "d3d12_xb1", "--negative-control"])
        out = buf.getvalue()
        self.assertEqual(rc, 0, out)
        for idx in range(1, 9):
            self.assertIn(f"NC-R{idx} [PASS]", out)

    def test_individual_nc_r1_to_nc_r8_defects_fail_and_name_subsystem(self):
        def _msgs(rep):
            out = []
            for lk in ("layer1", "layer2", "layer3", "layer4"):
                out.extend(i["message"] for i in rep[lk]["issues"] if i["severity"] == "error")
            return " | ".join(out)

        with tempfile.TemporaryDirectory(prefix="xb1_ncr_unit_") as tmp_s:
            tmp = Path(tmp_s)

            # NC-R1: Car-space wetness/cloud-shadow slide
            x1, n1 = rpa._write_clean_synthetic_xb1_pair(tmp / "r1")
            st = json.loads((n1 / "xb1_state.json").read_text(encoding="utf-8"))
            st["xb1_diagnostics"]["reprojection_puddle_iou"] = 0.25
            (n1 / "xb1_state.json").write_text(json.dumps(st), encoding="utf-8")
            rep1 = rpa.analyze_xb1_bundle_dir(x1, n1, require_artifacts=True)
            self.assertFalse(rep1["passed"])
            self.assertIn("world_wetness", _msgs(rep1))

            # NC-R2: Missing intermediate passes
            x2, n2 = rpa._write_clean_synthetic_xb1_pair(tmp / "r2")
            pg = json.loads((n2 / "pass_graph.json").read_text(encoding="utf-8"))
            pg["passes"] = [p for p in pg["passes"] if p["name"] != "lut8_composite_cs"]
            (n2 / "pass_graph.json").write_text(json.dumps(pg), encoding="utf-8")
            rep2 = rpa.analyze_xb1_bundle_dir(x2, n2, require_artifacts=True)
            self.assertFalse(rep2["passed"])
            self.assertIn("lut8_composite_cs", _msgs(rep2))

            # NC-R3: Missing mandatory HDR RT + depth artifact
            x3, n3 = rpa._write_clean_synthetic_xb1_pair(tmp / "r3")
            (n3 / "rt_post_msaa_hdr.exr").unlink()
            rep3 = rpa.analyze_xb1_bundle_dir(x3, n3, require_artifacts=True)
            self.assertFalse(rep3["passed"])
            self.assertIn("rt_post_msaa_hdr.exr", _msgs(rep3))

            # NC-R4: Pre-bloom HDR clip at 4.0
            x4, n4 = rpa._write_clean_synthetic_xb1_pair(tmp / "r4")
            clipped = np.clip(rpa.read_hdr_rt(n4 / "rt_post_msaa_hdr.exr"), 0.0, 4.0)
            rpa.write_hdr_f32(n4 / "rt_post_msaa_hdr.exr", clipped)
            rep4 = rpa.analyze_xb1_bundle_dir(x4, n4, require_artifacts=True)
            self.assertFalse(rep4["passed"])
            self.assertIn("tonemap_msaa_resolve", _msgs(rep4))

            # NC-R5: Zeroed headlight casters
            x5, n5 = rpa._write_clean_synthetic_xb1_pair(tmp / "r5")
            st5 = json.loads((n5 / "xb1_state.json").read_text(encoding="utf-8"))
            st5["xb1_diagnostics"]["headlight_occluder_drop_pct"] = 0.0
            (n5 / "xb1_state.json").write_text(json.dumps(st5), encoding="utf-8")
            rep5 = rpa.analyze_xb1_bundle_dir(x5, n5, require_artifacts=True)
            self.assertFalse(rep5["passed"])
            self.assertIn("headlight_shadow_pass", _msgs(rep5))

            # NC-R6: Coastal ocean bypass
            x6, n6 = rpa._write_clean_synthetic_xb1_pair(tmp / "r6")
            st6 = json.loads((n6 / "xb1_state.json").read_text(encoding="utf-8"))
            st6["xb1_diagnostics"]["water_coastal_vs_retail_delta"] = 0.0
            (n6 / "xb1_state.json").write_text(json.dumps(st6), encoding="utf-8")
            rep6 = rpa.analyze_xb1_bundle_dir(x6, n6, require_artifacts=True)
            self.assertFalse(rep6["passed"])
            self.assertIn("world_water_family", _msgs(rep6))

            # NC-R7: Cockpit exposure leak in chase cam
            x7, n7 = rpa._write_clean_synthetic_xb1_pair(tmp / "r7")
            st7 = json.loads((n7 / "xb1_state.json").read_text(encoding="utf-8"))
            st7["cockpit_exposure_blend"] = 0.35
            (n7 / "xb1_state.json").write_text(json.dumps(st7), encoding="utf-8")
            rep7 = rpa.analyze_xb1_bundle_dir(x7, n7, require_artifacts=True)
            self.assertFalse(rep7["passed"])
            self.assertIn("exposure_cockpit", _msgs(rep7))

            # NC-R8: Shadowed IBL crush & glow
            x8, n8 = rpa._write_clean_synthetic_xb1_pair(tmp / "r8")
            st8 = json.loads((n8 / "xb1_state.json").read_text(encoding="utf-8"))
            st8["xb1_diagnostics"]["shadowed_ibl_luma_ratio"] = 0.22
            (n8 / "xb1_state.json").write_text(json.dumps(st8), encoding="utf-8")
            rep8 = rpa.analyze_xb1_bundle_dir(x8, n8, require_artifacts=True)
            self.assertFalse(rep8["passed"])
            self.assertIn("xb1_clamp_shadowed_ibl", _msgs(rep8))

    def test_azimuth_v2_hardware_pass_graph_and_raw_cb_bin_decoding(self):
        """Regression test for live Azimuth v2.3 proxy bundles (hardware pass_graph + raw .bin CBs)."""
        import struct
        from PIL import Image

        with tempfile.TemporaryDirectory(prefix="xb1_azm_v2_") as tmp_s:
            bdir = Path(tmp_s) / "xb1_s1_live"
            (bdir / "cbuffers").mkdir(parents=True)
            (bdir / "xb1_state.json").write_text(
                json.dumps({"schema_version": 2, "oracle_format": "d3d12_xb1", "width": 64, "height": 64, "max_msaa_samples": 4}),
                encoding="utf-8",
            )
            (bdir / "pass_graph.json").write_text(
                json.dumps({
                    "schema_version": 2,
                    "total_draws": 1800,
                    "total_dispatches": 53,
                    "passes": [
                        {"pass_index": 0, "type": "graphics", "rt_count": 0, "sample_count": 1, "dsv_format": "R32_TYPELESS", "rt_formats": [], "draws": 160, "dispatches": 0},
                        {"pass_index": 1, "type": "graphics", "rt_count": 1, "sample_count": 4, "dsv_format": "R32_TYPELESS", "rt_formats": ["R11G11B10_FLOAT"], "draws": 1200, "dispatches": 0},
                        {"pass_index": 2, "type": "compute", "rt_count": 0, "sample_count": 1, "dsv_format": "UNKNOWN", "rt_formats": [], "draws": 0, "dispatches": 53},
                        {"pass_index": 3, "type": "graphics", "rt_count": 1, "sample_count": 1, "dsv_format": "UNKNOWN", "rt_formats": ["R10G10B10A2_UNORM"], "draws": 1, "dispatches": 0},
                    ],
                }),
                encoding="utf-8",
            )
            # Pack raw ImageProcPostProcessConstBuffer binary (Main Hable W=11.0, A=0.301)
            cb_raw = bytearray(256)
            struct.pack_into("<4f", cb_raw, 0, 0.74, 0.9, 0.004, 4.0)
            struct.pack_into("<4f", cb_raw, 16, 0.025, 0.07, 0.25, 0.069)
            struct.pack_into("<4f", cb_raw, 32, 11.0, 0.301, 0.1, 0.2)
            struct.pack_into("<4f", cb_raw, 48, 0.2, 0.001, 0.3, 0.0)
            struct.pack_into("<4f", cb_raw, 80, 0.0, 18.0, 85.0, 160.0)
            struct.pack_into("<4f", cb_raw, 96, 3.0, 1.9, 1.0, 0.6)
            (bdir / "cbuffers" / "pass_055_cb21_240.bin").write_bytes(bytes(cb_raw))
            (bdir / "cbuffers" / "cb_bindings.json").write_text(json.dumps({"bindings": []}), encoding="utf-8")

            depth = np.full((64, 64), 0.85, dtype="<f4")
            (bdir / "depth.f32").write_bytes(struct.pack("<4I", 0x44323346, 64, 64, 0) + depth.tobytes())
            rpa.write_hdr_f32(bdir / "rt_post_msaa_hdr.exr", np.full((64, 64, 3), 14.875, dtype=np.float32))
            rpa.write_hdr_f32(bdir / "rt_bloom_hdr.exr", np.full((16, 16, 3), 1.5, dtype=np.float32))
            (bdir / "rt_lut3d_16.bin").write_bytes(bytes(16 * 16 * 16 * 4))
            Image.fromarray(np.full((64, 64, 3), 120, dtype=np.uint8), mode="RGB").save(bdir / "final_ldr.png")

            rep = rpa.analyze_xb1_bundle_dir(bdir, require_artifacts=True)
            self.assertTrue(rep["passed"], rep)
            self.assertIn("ImageProcPostProcessConstBuffer.FilmicParams1", rep["layer3"]["comparisons"])
            self.assertEqual(rep["layer3"]["comparisons"]["ImageProcPostProcessConstBuffer.FilmicParams1"]["xb1"][0], 11.0)
            self.assertAlmostEqual(rep["layer4"]["hdr_targets"]["rt_post_msaa_hdr.exr"]["xb1_peak"], 14.875, places=3)

    def test_xenos_fh1frame_backward_compatibility(self):
        """Existing xenos_fh1frame mode & NC1..NC11 remain 100% backward-compatible."""
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = rpa.main(["--game", "fh1", "--negative-control"])
        self.assertEqual(rc, 0, buf.getvalue())
        self.assertIn("NC1 [PASS]", buf.getvalue())
        self.assertIn("NC11 [PASS]", buf.getvalue())


if __name__ == "__main__":
    unittest.main()
