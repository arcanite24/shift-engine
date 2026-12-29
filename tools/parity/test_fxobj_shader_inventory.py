"""Unit tests for FH2 .fxobj shader family asset inventory in audit-coverage.py."""

from __future__ import annotations

import runpy
import tempfile
import unittest
import zipfile
from pathlib import Path

AUDIT = runpy.run_path(str(Path(__file__).with_name("audit-coverage.py")))


class Fh2FxobjShaderInventoryTests(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.media = self.root / "media"

    def _write_zip(self, rel: str, entries: list[str]) -> Path:
        zp = self.media / rel
        zp.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(zp, "w") as zf:
            for entry in entries:
                zf.writestr(entry, b"FXOBJ")
        return zp

    def _touch(self, rel: str) -> Path:
        p = self.media / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b"FXOBJ")
        return p

    def test_track_car_and_homespace_inventory(self) -> None:
        self._write_zip(
            "tracks/Anthem/bin.zip",
            [
                "shaders/ANIM_FLAG_DIFF_SPEC_NORM_3_LM.fxobj",
                "shaders/DIFF_TREEBEND_1_NOANIM.fxobj",
                "shaders/H_BLND3_SPEC_AO_LM.fxobj",
                "shaders/H_DIFF_SPEC_2_AO_LM.fxobj",
                "shaders/H_DIFF_OPAC_1.fxobj",
                "shaders/H_DIFF_EMISSIVE_2.fxobj",
                "shaders/H_ROAD_WET.fxobj",
                "shaders/WATER_OCEAN.fxobj",
                "shaders/H_DIFF_FLIPBOOK_NOLIGHT_1.fxobj",
                "shaders/DIFF_GLOW_1.fxobj",
                "shaders/H_DIFF_MASK_FADE_1.fxobj",
                "shaders/ROAD_DECAL_DEPTHBIAS.fxobj",
                "shaders/TUNNEL_UNDERGROUND.fxobj",
                "shaders/MYSTERY_SHADER.fxobj",
                "models/ignore_me.pgeo",
            ],
        )
        self._write_zip(
            "tracks/uiautoshow/bin.zip",
            ["shaders/H_DIFF_SPEC_1.fxobj", "shaders/H_DIFF_EMISSIVE_2.fxobj"],
        )
        self._write_zip(
            "tracks/uipaintshop/bin.zip",
            ["shaders/H_DIFF_OPAC_1.fxobj"],
        )
        self._write_zip(
            "tracks/test/bin.zip",
            ["shaders/H_DIFF_1.fxobj"],
        )
        self._touch("shaders/Cars/Bentley_paint.fxobj")
        self._touch("shaders/Cars/car_dropshadow.fxobj")
        self._touch("shaders/Cars/brake_carbon_fiber.fxobj")
        self._touch("shaders/Cars/cockpit_bump_leather.fxobj")
        self._touch("shaders/Cars/glass_tint.fxobj")
        self._touch("shaders/Cars/chrome.fxobj")
        self._touch("shaders/Cars/headlight_lens_lamp.fxobj")
        self._touch("shaders/Cars/master_base.fxobj")
        self._touch("shaders/track/reference.fxobj")
        self._touch("shaders/DriverHands/Wristband.fxobj")
        self._touch("shaders/v2/particle_smoke.fxobj")

        inv = AUDIT["inventory_fh2_fxobj_shaders"]([self.media])
        self.assertEqual(inv["schema"], "shift-engine.fh2-fxobj-shader-inventory.v1")
        self.assertTrue(inv["inventory_only"])
        self.assertFalse(inv["behavioral_coverage_verified"])

        s = inv["summary"]
        self.assertEqual(s["track_total"], 15)
        self.assertEqual(s["car_total"], 8)
        self.assertEqual(s["homespace_total"], 3)
        self.assertEqual(s["driver_hands_total"], 1)
        self.assertEqual(s["vfx_v2_total"], 1)
        self.assertEqual(s["test_track_total"], 1)

        # Inventory MUST NEVER mark any shader as SUPPORTED or verified.
        self.assertEqual(s["track_status"], {"INVENTORIED_UNVERIFIED": 15})
        self.assertEqual(s["car_status"], {"INVENTORIED_UNVERIFIED": 8})
        self.assertEqual(s["homespace_status"], {"INVENTORIED_UNVERIFIED": 3})

        tf = s["track_families"]
        self.assertEqual(tf["animated_cloth"], 1)
        self.assertEqual(tf["vegetation"], 1)
        self.assertEqual(tf["terrain_multiblend"], 1)
        self.assertEqual(tf["opaque_prop"], 2)  # H_DIFF_SPEC_2_AO_LM + reference
        self.assertEqual(tf["transparent_blend"], 1)
        self.assertEqual(tf["emissive"], 1)
        self.assertEqual(tf["road_surface"], 1)
        self.assertEqual(tf["water"], 1)
        self.assertEqual(tf["led_emissive"], 1)
        self.assertEqual(tf["glow_pollution"], 1)
        self.assertEqual(tf["fade_prop"], 1)
        self.assertEqual(tf["road_decal_depthbias"], 1)
        self.assertEqual(tf["tunnel_underground"], 1)
        self.assertEqual(tf["other"], 1)

        cf = s["car_families"]
        self.assertEqual(cf["oem_special_paint"], 1)
        self.assertEqual(cf["car_dropshadow"], 1)
        self.assertEqual(cf["wheel_brake"], 1)
        self.assertEqual(cf["cockpit_interior"], 1)
        self.assertEqual(cf["car_glass"], 2)  # glass_tint + headlight_lens_lamp (lens)
        self.assertEqual(cf["car_paint"], 1)
        self.assertEqual(cf["car_master_container"], 1)

    def test_inventory_supports_tu_media_zip_overlay(self) -> None:
        self._write_zip(
            "media.zip",
            [
                "shaders/Cars/badge.fxobj",
                "tracks/Anthem/H_DIFF_1.fxobj",
                "tracks/uiworkshop/H_DIFF_1.fxobj",
            ],
        )
        inv = AUDIT["inventory_fh2_fxobj_shaders"]([self.root])
        self.assertEqual(inv["summary"]["car_total"], 1)
        self.assertEqual(inv["summary"]["track_total"], 1)
        self.assertEqual(inv["summary"]["homespace_total"], 1)
        self.assertFalse(inv["behavioral_coverage_verified"])

    def test_empty_root_returns_zero_inventory_and_never_verified(self) -> None:
        empty = self.root / "empty_media"
        empty.mkdir()
        inv = AUDIT["inventory_fh2_fxobj_shaders"]([empty])
        self.assertEqual(inv["summary"]["track_total"], 0)
        self.assertEqual(inv["summary"]["car_total"], 0)
        self.assertEqual(inv["summary"]["homespace_total"], 0)
        self.assertFalse(inv["behavioral_coverage_verified"])


if __name__ == "__main__":
    unittest.main()
