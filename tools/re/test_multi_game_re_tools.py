"""Unit tests for centralized multi-game RE tooling (FH1/FH2/FM3).

Covers:
  - parity/games.toml config & shader search dir resolution for fh1, fh2, fm3
  - ghidra-mcp.py CLI construction for ghidra_mcp 2.0 (no legacy flags) + --print-target
  - Multi-technique FXLite .fxobj indexing by (fxobj, technique/pass, microcode_hash)
  - FH1FRM01 frame dump replay + 4-level structural draw verification + negative controls
  - 5-Layer runtime parity analyzer + NC1-NC6 negative controls across fh1/fh2/fm3
"""
from __future__ import annotations

import hashlib
import importlib.util
import io
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOLS_RE = ROOT / "tools" / "re"
TOOLS_PARITY = ROOT / "tools" / "parity"
GAMES_TOML = ROOT / "parity" / "games.toml"


def _load_script(name: str, path: Path):
    if name in sys.modules:
        return sys.modules[name]
    parent = str(path.parent)
    if parent not in sys.path:
        sys.path.insert(0, parent)
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


fxobj_inspect = _load_script("fxobj_inspect", TOOLS_RE / "fxobj-inspect.py")
pixel_inspect = _load_script("inspect_fh1_pixel", TOOLS_RE / "inspect-fh1-pixel.py")
verify_draws = _load_script("verify_fh1_frame_draws", TOOLS_RE / "verify-fh1-frame-draws.py")
parity_analyzer = _load_script("runtime_parity_analyzer", TOOLS_RE / "runtime-parity-analyzer.py")
ghidra_mcp = _load_script("ghidra_mcp_launcher", TOOLS_PARITY / "ghidra-mcp.py")


def _build_shader_container(code: bytes, *, is_vs: bool, samplers: list[tuple[int, str]] | None = None) -> bytes:
    """Build a minimal big-endian Xenos 0x102A11xx ShaderContainer with optional CTAB samplers."""
    assert len(code) % 12 == 0 and len(code) > 0
    samplers = samplers or []
    ctab_off = 36

    # Build CTAB payload: 5 uint32 header + 20-byte constant infos + NUL-terminated names.
    info_off = 28
    info_entries = bytearray()
    strings = bytearray()
    str_base = info_off + 20 * len(samplers)
    for slot, name in samplers:
        name_off = str_base + len(strings)
        strings.extend(name.encode("ascii") + b"\x00")
        # name_off(I), reg_set=3(sampler)(H), reg_idx(H), reg_cnt=1(H), pad(10B)
        info_entries.extend(struct.pack(">IHHH10s", name_off, 3, slot, 1, b"\x00" * 10))
    ctab_body = struct.pack(">7I", 28, 0, 0, len(samplers), info_off, 0, 0) + bytes(info_entries) + bytes(strings)
    while len(ctab_body) % 4 != 0:
        ctab_body += b"\x00"
    # Prepend 4-byte container length before CTAB body (parse_ctab reads at cto + 4).
    ctab_blob = struct.pack(">I", len(ctab_body)) + ctab_body

    shader_off = ctab_off + len(ctab_blob)
    if is_vs:
        sh_blob = struct.pack(">9I", 0, len(code), 0, 0, 0, 0, 0, 0, 0)
    else:
        sh_blob = struct.pack(">8I", 0, len(code), 0, 0, 0, 0, 0, 0)
    vsize = shader_off + len(sh_blob)
    flags = 0x102A1101 if is_vs else 0x102A1100
    hdr = struct.pack(">9I", flags, vsize, len(code), 0, ctab_off, 0, shader_off, 0, 0)
    return hdr + ctab_blob + sh_blob + code


def _build_synthetic_multi_tech_fxobj(
    path: Path,
    shaders: list[bytes],
    techniques: list[tuple[str, list[tuple[str, int | None, int | None]]]],
) -> None:
    """Build a spec-exact synthetic Xbox 360 FXLite (0xA3D70141) multi-technique .fxobj."""
    # File layout:
    #   0x00..0x3F: 64B outer wrapper
    #   0x40..0x4B: FXL magic (0xA3D70141) + 2 size dwords
    #   base = 0x4C:
    #     +0x000..+0x2FF: FXL header (tech_ptr_off at +0x200, num_tech at +0x20C, pass_arr at +0x210, num_pass at +0x220)
    #     +0x300..: technique pointer array, technique structs (20B), pass structs (20B),
    #               pass state blocks (0x50B each, vs_rel/ps_rel at +0x48/+0x4C),
    #               shader containers (each preceded by 8B wrapper), and string table.
    buf = bytearray(0x4C + 0x300)
    buf[0x40:0x44] = fxobj_inspect.FXLITE_MAGIC
    base = 0x4C

    def align4() -> None:
        while (len(buf) - base) % 4 != 0:
            buf.append(0)

    # 1. Place wrapped shader containers and record their base-relative wrapper offsets.
    shader_rels: list[int] = []
    for sh in shaders:
        align4()
        shader_rels.append(len(buf) - base)
        buf.extend(struct.pack(">2I", 0, len(sh)))
        buf.extend(sh)

    # 2. Place string table for technique & pass names.
    str_rels: dict[str, int] = {}

    def add_str(s: str) -> int:
        if s not in str_rels:
            str_rels[s] = len(buf) - base
            buf.extend(s.encode("ascii") + b"\x00")
        return str_rels[s]

    for tname, passes in techniques:
        add_str(tname)
        for pname, _, _ in passes:
            add_str(pname)
    align4()

    # 3. Place pass state blocks (0x50 bytes each; +0x48 = vs_rel, +0x4C = ps_rel).
    pass_state_rels: list[list[int]] = []
    for _tname, passes in techniques:
        row: list[int] = []
        for _pname, vs_i, ps_i in passes:
            align4()
            st_rel = len(buf) - base
            state = bytearray(0x50)
            vs_rel = shader_rels[vs_i] if vs_i is not None else 0
            ps_rel = shader_rels[ps_i] if ps_i is not None else 0
            struct.pack_into(">2I", state, 0x48, vs_rel, ps_rel)
            buf.extend(state)
            row.append(st_rel)
        pass_state_rels.append(row)

    # 4. Place pass arrays (20 bytes per pass).
    align4()
    first_pass_rel = len(buf) - base
    tech_pass_rels: list[int] = []
    total_passes = 0
    for ti, (_tname, passes) in enumerate(techniques):
        tech_pass_rels.append(len(buf) - base)
        for pi, (pname, _, _) in enumerate(passes):
            buf.extend(struct.pack(">5I", str_rels[pname], 0, pass_state_rels[ti][pi], 0, 0))
            total_passes += 1

    # 5. Place technique structs (20 bytes each).
    align4()
    tech_struct_rels: list[int] = []
    for ti, (tname, passes) in enumerate(techniques):
        tech_struct_rels.append(len(buf) - base)
        buf.extend(struct.pack(">5I", str_rels[tname], len(passes), 0, 0, tech_pass_rels[ti]))

    # 6. Place technique pointer table.
    align4()
    tech_ptr_rel = len(buf) - base
    for rel in tech_struct_rels:
        buf.extend(struct.pack(">I", rel))

    # Patch FXL header fields.
    struct.pack_into(">I", buf, base + 0x200, tech_ptr_rel)
    struct.pack_into(">I", buf, base + 0x20C, len(techniques))
    struct.pack_into(">I", buf, base + 0x210, first_pass_rel)
    struct.pack_into(">I", buf, base + 0x220, total_passes)

    path.write_bytes(bytes(buf))


def _build_synthetic_fh1frame(
    path: Path,
    *,
    vs_code: bytes,
    ps_code: bytes,
    bound_tex_slots: list[int],
    rb_blend0: int = 0x00000001,  # src=ONE(1), dst=ZERO(0) -> opaque
    rb_colorcontrol: int = 0x00000000,
    pa_sc_mode: int = 0x00000002,  # cull back
) -> None:
    """Build a minimal valid FH1FRM01 frame dump with one draw call."""
    regs = [0] * 0x5000
    # Viewport 1280x720 (xscale=640, yscale=-360)
    vp_words = struct.unpack("<4I", struct.pack("<4f", 640.0, 640.0, -360.0, 360.0))
    for k, w in enumerate(vp_words):
        regs[pixel_inspect.REG_PA_CL_VPORT_XSCALE + k] = w
    regs[pixel_inspect.REG_RB_BLENDCONTROL0] = rb_blend0
    regs[pixel_inspect.REG_RB_COLORCONTROL] = rb_colorcontrol
    regs[pixel_inspect.REG_PA_SU_SC_MODE_CNTL] = pa_sc_mode

    # Bind requested texture fetch descriptors (dim=1 2D, 256x256 DXT1, addr=0x01000000 + slot*0x10000)
    for slot in bound_tex_slots:
        base_reg = pixel_inspect.FETCH_BASE + 6 * slot
        addr = 0x01000000 + slot * 0x10000
        regs[base_reg + 0] = 2  # kTexture
        regs[base_reg + 1] = addr | 18  # DXT1
        regs[base_reg + 2] = 255 | (255 << 13)  # 256x256
        regs[base_reg + 5] = 1 << 9  # 2D

    # Pack init shaders (little-endian dwords that read_frame_dump re-packs as big-endian)
    vs_words = struct.unpack(f">{len(vs_code) // 4}I", vs_code)
    ps_words = struct.unpack(f">{len(ps_code) // 4}I", ps_code)

    # Single PM4 Type-3 DRAW_INDX_2 packet (op=0x36, count=1 body word: TRILIST(4), 30 indices)
    pkt_hdr = (3 << 30) | (0 << 16) | (0x36 << 8)
    draw_init = 4 | (2 << 6) | (30 << 16)
    packets = (pkt_hdr, draw_init)

    out = bytearray()
    out.extend(b"FH1FRM01")
    out.extend(struct.pack("<Q", 42))
    out.extend(struct.pack("<I", len(regs)))
    out.extend(struct.pack(f"<{len(regs)}I", *regs))
    out.extend(struct.pack("<I", 2))  # init shaders: VS(0) and PS(1)
    out.extend(struct.pack("<II", 0, len(vs_words)))
    out.extend(struct.pack(f"<{len(vs_words)}I", *vs_words))
    out.extend(struct.pack("<II", 1, len(ps_words)))
    out.extend(struct.pack(f"<{len(ps_words)}I", *ps_words))
    out.extend(struct.pack("<I", len(packets)))
    out.extend(struct.pack(f">{len(packets)}I", *packets))
    out.extend(struct.pack("<I", 0))  # 0 memory blocks
    path.write_bytes(bytes(out))


class MultiGameConfigTests(unittest.TestCase):
    def test_games_toml_resolution_for_fh1_fh2_fm3_fm4(self):
        for game, expected_title_id in (
            ("fh1", "4D5309C9"),
            ("fh2", "4D530AA4"),
            ("fm3", "4D53084D"),
            ("fm4", "4D530910"),
        ):
            cfg = fxobj_inspect.get_game_config(game, GAMES_TOML)
            self.assertEqual(cfg["title_id"], expected_title_id)
            self.assertEqual(cfg["oracle_kind"], "recomp")
            self.assertTrue(cfg["oracle_repo"], f"Expected oracle_repo for {game}")
            dirs = fxobj_inspect.resolve_shader_search_dirs(game, GAMES_TOML)
            self.assertTrue(dirs, f"Expected shader search dirs for {game}")
            # Paths must be deduplicated case-insensitively
            norm = [str(p.resolve(strict=False)).casefold() for p in dirs]
            self.assertEqual(len(norm), len(set(norm)))

        with self.assertRaises(KeyError):
            fxobj_inspect.get_game_config("unknown_game_xyz", GAMES_TOML)

    def test_fm4_shader_search_includes_crimson_re_and_media_shaders(self):
        cfg = fxobj_inspect.get_game_config("fm4", GAMES_TOML)
        self.assertEqual(cfg["oracle_kind"], "recomp")
        self.assertIn("crimson-shift", cfg["oracle_repo"].replace("\\", "/").lower())
        self.assertEqual(cfg["ghidra_tu_program"], "default_tu4.bin")
        self.assertTrue(cfg["zword_tu_binary"].endswith("default_tu4.bin"))
        dirs = fxobj_inspect.resolve_shader_search_dirs("fm4", GAMES_TOML)
        joined = [str(p).replace("\\", "/").lower() for p in dirs]
        self.assertTrue(
            any("crimson-shift/.local/re/world/all/shaders" in p for p in joined),
            f"FM4 shader dirs missing crimson-shift unpacked shaders: {joined}",
        )
        self.assertTrue(
            any("crimson-shift/.local/game/disc/media/shaders" in p for p in joined),
            f"FM4 shader dirs missing crimson-shift disc media shaders: {joined}",
        )

    def test_fm3_shader_search_includes_cobalt_disc_shaders(self):
        dirs = fxobj_inspect.resolve_shader_search_dirs("fm3", GAMES_TOML)
        joined = [str(p).replace("\\", "/").lower() for p in dirs]
        self.assertTrue(
            any("cobalt-shift/.local/game/disc/media/shaders" in p for p in joined),
            f"FM3 shader dirs missing cobalt-shift disc media shaders: {joined}",
        )


class GhidraMcpCliTests(unittest.TestCase):
    def test_build_launch_command_uses_ghidra_mcp_2_0_flags_only(self):
        venv_py = Path("/tools/ghidra-mcp-venv/Scripts/python.exe")
        binary = Path("/game/default.xex")
        proj_dir = Path("/projects/fm3")
        ghidra_dir = Path("/tools/ghidra_12.1.3_PUBLIC")
        jar = Path("/downloads/GhidraMCP.jar")

        cmd = ghidra_mcp.build_launch_command(
            venv_py,
            binary=binary,
            proj_dir=proj_dir,
            proj_name="fm3",
            ghidra_dir=ghidra_dir,
            transport="stdio",
            save=False,
            ready_timeout=300.0,
            extension_jar=jar,
        )
        # Must NEVER emit legacy flags rejected by ghidra_mcp 2.0
        for legacy_flag in ("--project-path", "--program-name", "--read-only"):
            self.assertNotIn(legacy_flag, cmd)

        # Must emit ghidra_mcp 2.0 headless flags
        self.assertEqual(cmd[:4], [str(venv_py), "-m", "ghidra_mcp", "--headless"])
        self.assertIn("--binary", cmd)
        self.assertEqual(cmd[cmd.index("--binary") + 1], str(binary))
        self.assertIn("--project", cmd)
        self.assertEqual(cmd[cmd.index("--project") + 1], str(proj_dir))
        self.assertIn("--project-name", cmd)
        self.assertEqual(cmd[cmd.index("--project-name") + 1], "fm3")
        self.assertIn("--no-analyze", cmd)
        self.assertIn("--discard", cmd)
        self.assertNotIn("--save", cmd)
        self.assertIn("--extension-jar", cmd)
        self.assertEqual(cmd[cmd.index("--extension-jar") + 1], str(jar))

        cmd_save = ghidra_mcp.build_launch_command(
            venv_py,
            binary=binary,
            proj_dir=proj_dir,
            proj_name="fm3",
            ghidra_dir=ghidra_dir,
            save=True,
        )
        self.assertIn("--save", cmd_save)
        self.assertNotIn("--discard", cmd_save)
        self.assertNotIn("--extension-jar", cmd_save)

    def test_print_target_works_for_fh1_fh2_fm3_fm4(self):
        for game, expected_prog in (
            ("fh1", "default."),
            ("fh2", "default_tu2_ghidra.pe"),
            ("fm3", "default.xex"),
            ("fm4", "default"),
        ):
            buf = io.StringIO()
            with redirect_stdout(buf):
                ghidra_mcp.main(["--game", game, "--print-target"])
            out = buf.getvalue().strip()
            self.assertIn(f"game={game} ", out)
            self.assertIn(f"program={expected_prog}", out)

        buf_tu4 = io.StringIO()
        with redirect_stdout(buf_tu4):
            ghidra_mcp.main(["--game", "fm4", "--program", "tu4", "--print-target"])
        out_tu4 = buf_tu4.getvalue().strip()
        self.assertIn("game=fm4 selected=tu4 ", out_tu4)
        self.assertIn("program=default_tu4.bin", out_tu4)

    def test_resolve_binary_prefers_matching_program_name(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            other = tmp_p / "base.bin"
            other.write_bytes(b"bin")
            repo = tmp_p / "repo"
            xex = repo / ".local" / "game" / "codegen" / "default.xex"
            xex.parent.mkdir(parents=True)
            xex.write_bytes(b"xex")
            cfg = {"zword_base_binary": str(other), "oracle_repo": str(repo)}
            resolved = ghidra_mcp.resolve_binary(cfg, "base", "default.xex")
            self.assertEqual(resolved, xex)

    def test_installed_ghidra_mcp_2_0_parser_accepts_generated_args(self):
        """If the local ghidra-mcp-venv is present, verify its real argparse accepts our flags."""
        cfg = ghidra_mcp.load_game_config("fm3", GAMES_TOML)
        tools_dir = ghidra_mcp.expand_path(cfg["ghidra_tools_dir"])
        venv_py = tools_dir / "ghidra-mcp-venv" / "Scripts" / "python.exe"
        if not venv_py.is_file():
            self.skipTest("ghidra-mcp-venv not installed on this machine")
        cmd = ghidra_mcp.build_launch_command(
            venv_py,
            binary=Path("C:/fake/default.xex"),
            proj_dir=Path("C:/fake/proj"),
            proj_name="fm3",
            ghidra_dir=Path("C:/fake/ghidra"),
            save=False,
        )
        cli_args = cmd[3:]
        code = (
            "import json, sys; from ghidra_mcp.cli import build_parser; "
            "ns = build_parser().parse_args(json.loads(sys.argv[1])); "
            "assert ns.headless and ns.save is False and ns.no_analyze and ns.project_name == 'fm3'"
        )
        res = subprocess.run([str(venv_py), "-c", code, json.dumps(cli_args)], capture_output=True, text=True)
        self.assertEqual(res.returncode, 0, f"ghidra_mcp 2.0 rejected CLI args: {res.stderr}")


class MultiTechniqueFxobjIndexTests(unittest.TestCase):
    def test_monolithic_multi_technique_fxobj_indexing(self):
        vs_body = b"\x01\x02\x03\x04" * 6
        ps_body = b"\x11\x12\x13\x14" * 6
        ps_glass = b"\x21\x22\x23\x24" * 6
        sh_containers = [
            _build_shader_container(vs_body, is_vs=True),
            _build_shader_container(ps_body, is_vs=False, samplers=[(0, "s_diffuse"), (2, "s_normal")]),
            _build_shader_container(ps_glass, is_vs=False, samplers=[(0, "s_env")]),
        ]
        techniques = [
            ("body", [("p0", 0, 1)]),
            ("body_2", [("p0", 0, 1)]),  # intentionally shares PS/VS microcode with body/p0
            ("glass", [("p0", 0, 2)]),
            ("ZOnly", [("p0", 0, None)]),  # depth-only pass with null PS
        ]

        with tempfile.TemporaryDirectory() as tmp:
            fx_path = Path(tmp) / "shaders_v11.fxobj"
            _build_synthetic_multi_tech_fxobj(fx_path, sh_containers, techniques)

            parsed = fxobj_inspect.parse_fxobj_shaders(fx_path)
            self.assertEqual(len(parsed), 3)
            self.assertEqual(parsed[0]["techniques"], ["body/p0", "body_2/p0", "glass/p0", "ZOnly/p0"])
            self.assertEqual(parsed[1]["techniques"], ["body/p0", "body_2/p0"])
            self.assertEqual(parsed[2]["techniques"], ["glass/p0"])

            idx = fxobj_inspect.build_multi_technique_index(game="fm3", files=[fx_path])
            body_ps_hash = hashlib.sha1(ps_body).hexdigest()
            glass_ps_hash = hashlib.sha1(ps_glass).hexdigest()

            # Every (fxobj, technique/pass, microcode_hash) tuple is independently indexed!
            self.assertIn(("shaders_v11.fxobj", "body/p0", body_ps_hash), idx["by_key"])
            self.assertIn(("shaders_v11.fxobj", "body_2/p0", body_ps_hash), idx["by_key"])
            self.assertIn(("shaders_v11.fxobj", "glass/p0", glass_ps_hash), idx["by_key"])
            self.assertEqual(len(idx["by_code"][ps_body]), 2)
            self.assertEqual(len(idx["by_code"][ps_glass]), 1)

            # inspect-fh1-pixel describe_shader surfaces technique/pass names
            simple_idx = pixel_inspect.build_fxobj_index(game="fm3", search_dirs=[Path(tmp)])
            desc, matched_sh = pixel_inspect.describe_shader(ps_glass, simple_idx)
            self.assertIsNotNone(matched_sh)
            self.assertIn("shaders_v11::glass/p0", desc)

            # CLI --index-json works for --game fm3 --technique glass
            buf = io.StringIO()
            with redirect_stdout(buf):
                rc = fxobj_inspect.main(["--game", "fm3", "--file", str(fx_path), "--technique", "glass", "--index-json"])
            self.assertEqual(rc, 0)
            payload = json.loads(buf.getvalue())
            self.assertEqual(payload["game"], "fm3")
            self.assertTrue(any(e["technique"] == "glass" and e["stage"] == "ps" for e in payload["entries"]))


class StructuralDrawAndNegativeControlTests(unittest.TestCase):
    def test_verify_frame_draws_and_negative_controls_multi_game(self):
        vs_code = b"\xAA\xBB\xCC\xDD" * 6
        ps_code = b"\x55\x66\x77\x88" * 6
        sh_containers = [
            _build_shader_container(vs_code, is_vs=True),
            _build_shader_container(ps_code, is_vs=False, samplers=[(0, "DiffuseSamp"), (2, "NormalSamp")]),
        ]
        techniques = [("car_paint", [("p0", 0, 1)])]

        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            fx_dir = tmp_p / "shaders"
            fx_dir.mkdir()
            _build_synthetic_multi_tech_fxobj(fx_dir / "shaders_v11.fxobj", sh_containers, techniques)

            # Bind slots 0, 2 (active) AND slot 1 (stale/unused by PS CTAB!)
            dump_path = tmp_p / "test.fh1frame"
            _build_synthetic_fh1frame(dump_path, vs_code=vs_code, ps_code=ps_code, bound_tex_slots=[0, 1, 2])

            manifest_path = tmp_p / "native_manifest.json"
            manifest = {
                "draws": [
                    {
                        "draw_index": 0,
                        "effect": "shaders_v11::car_paint/p0",
                        "blend_mode": "opaque",
                        "bound_material_slots": {"0": "diffuse_tex", "2": "normal_tex"},
                    }
                ],
                "dedup_checks": [{"name": "distinct_cubemaps", "collided": False}],
            }
            manifest_path.write_text(json.dumps(manifest), encoding="utf-8")

            report_path = tmp_p / "report.json"
            buf = io.StringIO()
            with redirect_stdout(buf):
                rc = verify_draws.main([
                    "--game", "fm3",
                    "--shader-dir", str(fx_dir),
                    "--dump", str(dump_path),
                    "--draws", "0",
                    "--native-manifest", str(manifest_path),
                    "--negative-control",
                    "--json-out", str(report_path),
                ])
            self.assertEqual(rc, 0, buf.getvalue())
            report = json.loads(report_path.read_text(encoding="utf-8"))
            self.assertEqual(report["game"], "fm3")
            self.assertTrue(report["passed"])
            self.assertTrue(report["negative_controls_passed"])
            self.assertEqual(len(report["negative_controls"]), 5)
            for note in report["negative_controls"]:
                self.assertIn("[PASS]", note)

            # Confirm a broken manifest (binding stale slot s1) fails loudly!
            bad_manifest = tmp_p / "bad_manifest.json"
            manifest["draws"][0]["bound_material_slots"]["1"] = "wrong_stale_tex"
            bad_manifest.write_text(json.dumps(manifest), encoding="utf-8")
            buf_bad = io.StringIO()
            with redirect_stdout(buf_bad):
                rc_bad = verify_draws.main([
                    "--game", "fm3",
                    "--shader-dir", str(fx_dir),
                    "--dump", str(dump_path),
                    "--draws", "0",
                    "--native-manifest", str(bad_manifest),
                ])
            self.assertEqual(rc_bad, 1)
            bad_report = json.loads(buf_bad.getvalue())
            self.assertTrue(any("stale slot s1" in e for e in bad_report["errors"]))

    def _populate_complete_bundle_artifacts(
        self, bundle: Path, *, vs_code: bytes | None = None, ps_code: bytes | None = None
    ) -> None:
        import numpy as np  # type: ignore
        from PIL import Image  # type: ignore

        _build_synthetic_fh1frame(
            bundle / "xenos.fh1frame",
            vs_code=vs_code or (b"\xAA\xBB\xCC\xDD" * 6),
            ps_code=ps_code or (b"\x55\x66\x77\x88" * 6),
            bound_tex_slots=[0],
        )
        depth = np.full((32, 32), 20.0, dtype="<f4")
        (bundle / "native_depth.f32").write_bytes(struct.pack("<4I", 0x44323346, 32, 32, 0) + depth.tobytes())
        img = np.full((32, 32, 3), 120, dtype=np.uint8)
        Image.fromarray(img, mode="RGB").save(bundle / "xenos_final.png")
        Image.fromarray(img, mode="RGB").save(bundle / "native_final.png")

    def test_runtime_parity_analyzer_nc1_to_nc11_across_games(self):
        for game in ("fh1", "fh2", "fm3", "fm4"):
            ok, notes = parity_analyzer.run_negative_controls(game=game)
            self.assertTrue(ok, f"NC1-NC11 failed for {game}: {notes}")
            self.assertEqual(len(notes), 11)
            for i, note in enumerate(notes, 1):
                self.assertIn(f"NC{i} [PASS]", note)

    def test_runtime_parity_analyzer_recursive_discovery_and_empty_dir_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            empty_dir = tmp_p / "empty_run"
            empty_dir.mkdir()
            # 0-bundle --bundle-dir MUST exit non-zero (no 0-bundle false-PASS!)
            buf = io.StringIO()
            with redirect_stdout(buf):
                rc_empty = parity_analyzer.main([
                    "--game", "fm4",
                    "--bundle-dir", str(empty_dir),
                    "--no-fxobj",
                ])
            self.assertNotEqual(rc_empty, 0, "Expected non-zero exit for empty --bundle-dir")

            # Nested <run_dir>/<suite>/<frame>/bundle_meta.json MUST be discovered recursively!
            run_dir = tmp_p / "nested_run"
            b1 = run_dir / "suite_01_bernese_race" / "frame_0120"
            b2 = run_dir / "suite_03_lemans_tu4" / "frame_0240"
            b1.mkdir(parents=True)
            b2.mkdir(parents=True)
            guest, native = parity_analyzer._make_clean_synthetic_pair(game="fm4")
            for idx, b in enumerate((b1, b2), 1):
                (b / "bundle_meta.json").write_text(json.dumps({"bundle_label": f"fm4_b{idx}"}), encoding="utf-8")
                (b / "guest_state.json").write_text(json.dumps(guest), encoding="utf-8")
                (b / "native_manifest.json").write_text(json.dumps(native), encoding="utf-8")

            # Partial bundle (missing xenos.fh1frame, depth, PNGs) MUST HARD FAIL under default v2 mode!
            buf_part = io.StringIO()
            with redirect_stdout(buf_part):
                rc_part = parity_analyzer.main(["--game", "fm4", "--bundle-dir", str(run_dir), "--no-fxobj"])
            self.assertEqual(rc_part, 1, "Expected partial bundle without xenos/depth/PNG to fail under v2")

            # Now populate complete artifacts -> MUST PASS!
            for b in (b1, b2):
                self._populate_complete_bundle_artifacts(b)

            discovered = parity_analyzer.discover_bundles(run_dir)
            self.assertEqual(len(discovered), 2)
            out_dir = tmp_p / "out_nested"
            buf_ok = io.StringIO()
            with redirect_stdout(buf_ok):
                rc_ok = parity_analyzer.main([
                    "--game", "fm4",
                    "--bundle-dir", str(run_dir),
                    "--out-dir", str(out_dir),
                    "--no-fxobj",
                ])
            self.assertEqual(rc_ok, 0, buf_ok.getvalue())
            ledger = json.loads((out_dir / "parity_ledger.json").read_text(encoding="utf-8"))
            self.assertEqual(ledger["game"], "fm4")
            self.assertEqual(len(ledger["bundles"]), 2)
            self.assertTrue(ledger["overall_passed"])

    def test_runtime_parity_analyzer_fm4_circuit_lighting_and_unmatched_fxobj_gate(self):
        vs_code = b"\xAA\xBB\xCC\xDD" * 6
        ps_code = b"\x55\x66\x77\x88" * 6
        sh_containers = [
            _build_shader_container(vs_code, is_vs=True),
            _build_shader_container(ps_code, is_vs=False, samplers=[(0, "DiffuseSamp")]),
        ]
        techniques = [("fm4_track", [("p0", 0, 1)])]

        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            fx_dir = tmp_p / "shaders"
            fx_dir.mkdir()
            _build_synthetic_multi_tech_fxobj(fx_dir / "fm4_track.fxobj", sh_containers, techniques)

            bundle = tmp_p / "suite_01" / "frame_001"
            bundle.mkdir(parents=True)
            guest, native = parity_analyzer._make_clean_synthetic_pair(game="fm4")
            (bundle / "bundle_meta.json").write_text(json.dumps({"bundle_label": "bernese_01"}), encoding="utf-8")
            (bundle / "guest_state.json").write_text(json.dumps(guest), encoding="utf-8")
            (bundle / "native_manifest.json").write_text(json.dumps(native), encoding="utf-8")
            self._populate_complete_bundle_artifacts(bundle, vs_code=vs_code, ps_code=ps_code)

            # Matched .fxobj -> PASS (unmatched_fxobj_draws == 0)
            out_ok = tmp_p / "out_ok"
            buf_ok = io.StringIO()
            with redirect_stdout(buf_ok):
                rc_ok = parity_analyzer.main([
                    "--game", "fm4",
                    "--shader-dir", str(fx_dir),
                    "--bundle-dir", str(tmp_p / "suite_01"),
                    "--out-dir", str(out_ok),
                ])
            self.assertEqual(rc_ok, 0, buf_ok.getvalue())
            ledger_ok = json.loads((out_ok / "parity_ledger.json").read_text(encoding="utf-8"))
            self.assertEqual(ledger_ok["bundles"][0]["layer2"]["xenos_census"]["unmatched_fxobj_draws"], 0)
            self.assertTrue(ledger_ok["bundles"][0]["layer2"]["unmatched_fxobj_clean"])

            # Unmatched PS microcode -> MUST FAIL Layer 2 loudly!
            _build_synthetic_fh1frame(
                bundle / "xenos.fh1frame", vs_code=vs_code, ps_code=b"\x99\x88\x77\x66" * 6, bound_tex_slots=[0]
            )
            out_bad = tmp_p / "out_bad"
            buf_bad = io.StringIO()
            with redirect_stdout(buf_bad):
                rc_bad = parity_analyzer.main([
                    "--game", "fm4",
                    "--shader-dir", str(fx_dir),
                    "--bundle-dir", str(tmp_p / "suite_01"),
                    "--out-dir", str(out_bad),
                ])
            self.assertEqual(rc_bad, 1)
            ledger_bad = json.loads((out_bad / "parity_ledger.json").read_text(encoding="utf-8"))
            self.assertFalse(ledger_bad["overall_passed"])
            self.assertEqual(ledger_bad["bundles"][0]["layer2"]["xenos_census"]["unmatched_fxobj_draws"], 1)
            self.assertTrue(any(d["category"] == "unmatched_fxobj" for d in ledger_bad["defects"]))

            # Perturb FM4 circuit lighting registers (fog_params, sky_scale, sh_l1_g) -> Layer 3 fails!
            bad_native = json.loads(json.dumps(native))
            bad_native["lighting_and_post"]["fog_params"] = [250.0, 0.005, 0.2, 0.99]
            bad_native["lighting_and_post"]["sky_scale"] = [2.5, 0.0, 0.0, 1.0]
            bad_native["lighting_and_post"]["sh_l1_g"] = [0.99, 0.15, -0.04, 0.06]
            l3 = parity_analyzer.analyze_layer3_constants(guest, bad_native, game="fm4")
            self.assertFalse(l3["passed"])
            msgs = " ".join(i["message"] for i in l3["issues"])
            self.assertIn("fog_params", msgs)
            self.assertIn("sky_scale", msgs)
            self.assertIn("sh_l1_g", msgs)

    def test_runtime_parity_analyzer_constant_bank_and_cli_bundle(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            bundle = tmp_p / "bundle_fm3"
            bundle.mkdir()
            out_dir = tmp_p / "out"

            guest, native = parity_analyzer._make_clean_synthetic_pair(game="fm3")
            guest["constant_bank"] = {"c12": [1.0, 2.0, 3.0, 4.0]}
            native["constant_bank"] = {"c12": [1.0, 2.0, 3.0, 4.0]}
            (bundle / "guest_state.json").write_text(json.dumps(guest), encoding="utf-8")
            (bundle / "native_manifest.json").write_text(json.dumps(native), encoding="utf-8")
            self._populate_complete_bundle_artifacts(bundle)

            buf = io.StringIO()
            with redirect_stdout(buf):
                rc = parity_analyzer.main([
                    "--game", "fm3",
                    "--bundle-dir", str(bundle),
                    "--out-dir", str(out_dir),
                    "--negative-control",
                    "--no-fxobj",
                ])
            self.assertEqual(rc, 0, buf.getvalue())
            ledger = json.loads((out_dir / "parity_ledger.json").read_text(encoding="utf-8"))
            self.assertEqual(ledger["game"], "fm3")
            self.assertTrue(ledger["overall_passed"])
            self.assertTrue(ledger["negative_controls"]["passed"])
            md = (out_dir / "parity_coverage_matrix.md").read_text(encoding="utf-8")
            self.assertIn("Forza Motorsport 3", md)

            # Perturb c12 constant bank -> L3 must fail loudly!
            native["constant_bank"]["c12"] = [5.0, 2.0, 3.0, 4.0]
            l3 = parity_analyzer.analyze_layer3_constants(guest, native)
            self.assertFalse(l3["passed"])
            self.assertTrue(any("c12" in i["message"] for i in l3["issues"]))

    def test_runtime_parity_analyzer_fm4_layer3_c242_main_world_filter(self):
        """Layer 3 c242 fog_color aggregation must filter to main-camera world draws only,
        excluding mirror/cubemap/shadow viewports, car shaders, and zero-fog post draws."""
        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            fx_dir = tmp_p / "shaders"
            fx_dir.mkdir()
            vs_code = b"\x00\x01\x02\x03" * 6
            ps_world = b"\xAA\xBB\xCC\xDD" * 6
            ps_car = b"\x55\x66\x77\x88" * 6
            _build_synthetic_multi_tech_fxobj(
                fx_dir / "ROAD_BLND_2.fxobj",
                [
                    _build_shader_container(vs_code, is_vs=True),
                    _build_shader_container(ps_world, is_vs=False, samplers=[(0, "Blend_BSampler")]),
                ],
                [("Default", [("Rendering", 0, 1)])],
            )
            _build_synthetic_multi_tech_fxobj(
                fx_dir / "shaders_v16.fxobj",
                [
                    _build_shader_container(vs_code, is_vs=True),
                    _build_shader_container(ps_car, is_vs=False, samplers=[(0, "DiffuseSampler")]),
                ],
                [("Default", [("Rendering", 0, 1)])],
            )
            fx_multi = verify_draws.build_multi_fxobj_index(game="fm4", search_dirs=[fx_dir])

            guest, native = parity_analyzer._make_clean_synthetic_pair(game="fm4")
            guest["auth_lighting"]["fog_color_c242"] = [0.991, 0.992, 0.994, 10.0]
            native["lighting_and_post"]["fog_color"] = [0.991, 0.992, 0.994, 10.0]

            # Build multi-pass synthetic FH1FRM01 frame:
            # 3 mirror draws (384x128, stale c242=0.51), 3 car draws (1280x720, stale c242=0.14),
            # 3 post zero draws (1280x720, c242=0), and 2 main-camera world draws (1280x720, c242=0.991).
            lp = native["lighting_and_post"]
            fm4_regs = parity_analyzer.lighting_regs_for_game("fm4")

            def _pack_c(fog_rgb: tuple[float, float, float]) -> list[int]:
                c = [0.0] * (256 * 4)
                for rname, ridx in fm4_regs.items():
                    if rname in ("fog_params", "fog_consts2") or rname not in lp:
                        continue
                    v = list(lp[rname])
                    while len(v) < 4:
                        v.append(0.0)
                    c[ridx * 4 : ridx * 4 + 4] = [float(x) for x in v[:4]]
                c[242 * 4 : 242 * 4 + 4] = [fog_rgb[0], fog_rgb[1], fog_rgb[2], 1.0]
                return list(struct.unpack(f"<{len(c)}I", struct.pack(f"<{len(c)}f", *c)))

            def _type0(reg: int, words: list[int]) -> list[int]:
                return [((len(words) - 1) << 16) | reg] + words

            def _load_ps(code: bytes) -> list[int]:
                # PM4 Type-3 IM_LOAD_IMMEDIATE (op=0x2B): type=1 (PS), size_dwords, big-endian shader words
                w = list(struct.unpack(f">{len(code) // 4}I", code))
                body = [1, len(w)] + w
                return [(3 << 30) | ((len(body) - 1) << 16) | (0x2B << 8)] + body

            draw_pkt = [(3 << 30) | (0 << 16) | (0x36 << 8), 4 | (2 << 6) | (60 << 16)]
            regs = [0] * 0x5000
            for k, w in enumerate(struct.unpack("<4I", struct.pack("<4f", 640.0, 640.0, -360.0, 360.0))):
                regs[pixel_inspect.REG_PA_CL_VPORT_XSCALE + k] = w
            regs[pixel_inspect.REG_RB_BLENDCONTROL0] = 0x00000001
            regs[pixel_inspect.REG_PA_SU_SC_MODE_CNTL] = 0x00000002
            ps_c_base = pixel_inspect.ALU_BASE + 0x400
            for idx, val in enumerate(_pack_c((0.51, 0.55, 0.65))):
                regs[ps_c_base + idx] = val

            packets: list[int] = []
            # 3 mirror draws (384x128 -> xscale=192, yscale=-64)
            mirror_vp = list(struct.unpack("<4I", struct.pack("<4f", 192.0, 192.0, -64.0, 64.0)))
            packets += _type0(pixel_inspect.REG_PA_CL_VPORT_XSCALE, mirror_vp)
            for _ in range(3):
                packets += draw_pkt
            # Switch to main viewport 1280x720 + car shader with stale cubemap c242=(0.14, 0.32, 0.52)
            main_vp = list(struct.unpack("<4I", struct.pack("<4f", 640.0, 640.0, -360.0, 360.0)))
            packets += _type0(pixel_inspect.REG_PA_CL_VPORT_XSCALE, main_vp)
            packets += _load_ps(ps_car)
            packets += _type0(ps_c_base + 242 * 4, list(struct.unpack("<4I", struct.pack("<4f", 0.14, 0.32, 0.52, 1.0))))
            for _ in range(3):
                packets += draw_pkt
            # 3 world draws with zero c242 (glass/post)
            packets += _load_ps(ps_world)
            packets += _type0(ps_c_base + 242 * 4, list(struct.unpack("<4I", struct.pack("<4f", 0.0, 0.0, 0.0, 0.0))))
            for _ in range(3):
                packets += draw_pkt
            # 2 main-camera world draws with true directional fog c242=(0.991, 0.992, 0.994)
            packets += _type0(ps_c_base + 242 * 4, list(struct.unpack("<4I", struct.pack("<4f", 0.991, 0.992, 0.994, 1.0))))
            for _ in range(2):
                packets += draw_pkt

            vs_words = struct.unpack(f">{len(vs_code) // 4}I", vs_code)
            ps_words = struct.unpack(f">{len(ps_world) // 4}I", ps_world)
            dump = tmp_p / "xenos.fh1frame"
            out = bytearray(b"FH1FRM01")
            out.extend(struct.pack("<Q", 1))
            out.extend(struct.pack("<I", len(regs)))
            out.extend(struct.pack(f"<{len(regs)}I", *regs))
            out.extend(struct.pack("<I", 2))
            out.extend(struct.pack("<II", 0, len(vs_words)))
            out.extend(struct.pack(f"<{len(vs_words)}I", *vs_words))
            out.extend(struct.pack("<II", 1, len(ps_words)))
            out.extend(struct.pack(f"<{len(ps_words)}I", *ps_words))
            out.extend(struct.pack("<I", len(packets)))
            out.extend(struct.pack(f">{len(packets)}I", *packets))
            out.extend(struct.pack("<I", 0))
            dump.write_bytes(bytes(out))

            l2, xenos_regs = parity_analyzer.analyze_layer2_draws(
                native, dump, fx_multi=fx_multi, game="fm4"
            )
            self.assertTrue(l2["passed"], l2["issues"])
            self.assertIn("fog_color", xenos_regs)
            self.assertAlmostEqual(xenos_regs["fog_color"][0], 0.991, places=3)
            self.assertAlmostEqual(xenos_regs["fog_color"][1], 0.992, places=3)
            self.assertAlmostEqual(xenos_regs["fog_color"][2], 0.994, places=3)
            l3_ok = parity_analyzer.analyze_layer3_constants(guest, native, xenos_regs=xenos_regs, game="fm4")
            self.assertTrue(l3_ok["passed"], l3_ok["issues"])

            # Negative control: drift native fog_color -> Layer 3 MUST fail loudly on c242!
            bad_native = json.loads(json.dumps(native))
            bad_native["lighting_and_post"]["fog_color"] = [0.51, 0.55, 0.65, 10.0]
            l3_bad = parity_analyzer.analyze_layer3_constants(guest, bad_native, xenos_regs=xenos_regs, game="fm4")
            self.assertFalse(l3_bad["passed"])
            self.assertTrue(any("fog_color" in i["message"] for i in l3_bad["issues"]))


if __name__ == "__main__":
    unittest.main()
