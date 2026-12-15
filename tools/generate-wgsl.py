#!/usr/bin/env python3
"""Generate WebGPU-compliant WGSL shaders from apps/carview/shaders/*.{vert,frag}.

Transforms Vulkan GLSL 450 shaders into WebGPU-valid WGSL via naga-cli:
  - Expands #include directives (stripping GL_GOOGLE_include_directive).
  - Evaluates simple #define/#ifdef guards cleanly before sampler splitting.
  - Moves layout(push_constant) uniform blocks to set=2, binding=0 (dynamic UBO).
  - Splits combined sampler2D/samplerCube/sampler3D/sampler2DShadow at (set, binding)
    into separate texture at (set, binding) and sampler at (set, binding + 16).
  - Compiles with `naga --input-kind glsl` and validates the resulting WGSL with `naga`.
  - Optionally emits C++ string-literal headers for embedding into the WASM binary.
"""
from __future__ import annotations

import argparse
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SHADERS_DIR = ROOT / "apps" / "carview" / "shaders"
PREBUILT_WGSL_DIR = SHADERS_DIR / "prebuilt" / "wgsl"

# All raster shaders used by Renderer + Showroom on the non-RT, non-bindless path.
WEBGPU_SHADERS = [
    "car.vert",
    "car.frag",
    "showroom.vert",
    "showroom.frag",
    "showroom_opaque.frag",
    "mask.frag",
    "world.vert",
    "world.frag",
    "world_opaque.frag",
    "shadow.frag",
    "sky.vert",
    "sky.frag",
    "stars.vert",
    "stars.frag",
    "glow.vert",
    "glow.frag",
    "particle.vert",
    "particle.frag",
    "skid.vert",
    "skid.frag",
    "contact_shadow.vert",
    "contact_shadow.frag",
    "env_prefilter.frag",
    "post.vert",
    "post.frag",
    "bloom_down.frag",
    "bloom_up.frag",
    "ssao.frag",
    "sscs.frag",
    "ssr.frag",
    "volumetric.frag",
    "fxaa.frag",
    "upscale.frag",
    "motion_vectors.frag",
    "mblur_tile.frag",
    "temporal_upscale.frag",
    "inspector_preview.frag",
    "hdr_output.frag",
    "ui.vert",
    "ui.frag",
    "ui_fast.vert",
    "ui_fast.frag",
    "ui_blur.frag",
    "ui4_mesh.vert",
    "ui4_mesh.frag",
]

SAMPLER_SPLIT_MAP = {
    "sampler2D": ("texture2D", "sampler"),
    "sampler2DArray": ("texture2DArray", "sampler"),
    "samplerCube": ("textureCube", "sampler"),
    "sampler3D": ("texture3D", "sampler"),
    "sampler2DShadow": ("texture2D", "samplerShadow"),
    "sampler2DArrayShadow": ("texture2DArray", "samplerShadow"),
}

SAMPLER_DECL_RE = re.compile(
    r"layout\s*\(\s*set\s*=\s*(\d+)\s*,\s*binding\s*=\s*(\d+)\s*\)\s*"
    r"uniform\s+(?:(?:highp|mediump|lowp)\s+)?(sampler2DArrayShadow|sampler2DArray|sampler2DShadow|sampler2D|samplerCube|sampler3D)\s+(\w+)(?:\[(\d+)\])?\s*;"
)

PUSH_CONST_RE = re.compile(r"layout\s*\(\s*push_constant\s*\)\s*uniform\b")
PRECISION_STMT_RE = re.compile(r"^\s*precision\s+(?:highp|mediump|lowp)\s+\w+\s*;\s*$", re.M)
PRECISION_QUAL_RE = re.compile(r"\b(?:highp|mediump|lowp)\s+")


def expand_includes(src: str, base_dir: pathlib.Path) -> str:
    def _repl(match: re.Match[str]) -> str:
        inc_path = base_dir / match.group(1)
        return expand_includes(inc_path.read_text(encoding="utf-8"), inc_path.parent)

    out = re.sub(r'^\s*#extension\s+GL_GOOGLE_include_directive\s*:.*$', "", src, flags=re.M)
    out = re.sub(r'^\s*#include\s+"([^"]+)"\s*$', _repl, out, flags=re.M)
    return out


def strip_inactive_gpu_driven_blocks(src: str) -> str:
    """Resolve `#ifdef GPU_DRIVEN` blocks (always false for WebGPU non-bindless path)."""
    lines = src.splitlines(keepends=True)
    out: list[str] = []
    # Track simple stack of (is_gpu_driven_branch, active)
    stack: list[tuple[bool, bool]] = []

    def is_active() -> bool:
        return all(act for _, act in stack)

    for line in lines:
        s = line.strip()
        if re.match(r"^#ifdef\s+GPU_DRIVEN\b", s):
            stack.append((True, False))
            continue
        if re.match(r"^#ifndef\s+GPU_DRIVEN\b", s):
            stack.append((True, True))
            continue
        if re.match(r"^#if\b", s) or re.match(r"^#ifdef\b", s) or re.match(r"^#ifndef\b", s):
            stack.append((False, True))
            if is_active():
                out.append(line)
            continue
        if re.match(r"^#else\b", s):
            if stack and stack[-1][0]:
                _, prev = stack[-1]
                stack[-1] = (True, not prev)
                continue
            if is_active():
                out.append(line)
            continue
        if re.match(r"^#endif\b", s):
            if stack:
                is_gd, _ = stack.pop()
                if is_gd:
                    continue
            if is_active():
                out.append(line)
            continue
        if is_active():
            out.append(line)
    return "".join(out)


def rewrite_glsl_for_webgpu(src: str, base_dir: pathlib.Path) -> str:
    """Rewrite Vulkan GLSL 450 -> split-sampler + set=2 UBO GLSL for naga -> WGSL."""
    src = expand_includes(src, base_dir)
    src = strip_inactive_gpu_driven_blocks(src)

    # WGSL is always f32/i32/u32; strip GLSL precision statements and qualifiers
    # because naga's GLSL frontend rejects precision qualifiers on struct fields/params.
    src = PRECISION_STMT_RE.sub("", src)
    src = PRECISION_QUAL_RE.sub("", src)

    # Move push constants to set=2, binding=0 (dynamic uniform buffer).
    src = PUSH_CONST_RE.sub("layout(set = 2, binding = 0) uniform", src)

    # Collect and replace combined sampler declarations (including fixed arrays like glow_tex[7]).
    samplers: dict[str, str] = {}
    array_samplers: dict[str, tuple[str, int]] = {}

    def _split_decl(match: re.Match[str]) -> str:
        set_idx = int(match.group(1))
        bind_idx = int(match.group(2))
        stype = match.group(3)
        name = match.group(4)
        arr_len = int(match.group(5)) if match.group(5) else 0
        tex_type, smp_type = SAMPLER_SPLIT_MAP[stype]
        if arr_len > 0:
            array_samplers[name] = (stype, arr_len)
            decls = [
                f"layout(set = {set_idx}, binding = {bind_idx + i}) uniform {tex_type} {name}_{i}_tex;"
                for i in range(arr_len)
            ]
            decls.append(f"layout(set = {set_idx}, binding = {bind_idx + 16}) uniform {smp_type} {name}_smp;")
            return "\n".join(decls)
        samplers[name] = stype
        return (
            f"layout(set = {set_idx}, binding = {bind_idx}) uniform {tex_type} {name}_tex;\n"
            f"layout(set = {set_idx}, binding = {bind_idx + 16}) uniform {smp_type} {name}_smp;"
        )

    src = SAMPLER_DECL_RE.sub(_split_decl, src)

    # Rewrite helper functions taking `sampler2D param` (e.g. sample_catmull_rom in temporal_upscale.frag).
    # Only occurs in helper signatures with a single sampler2D parameter.
    if "sample_catmull_rom(sampler2D tex," in src:
        src = src.replace("sample_catmull_rom(sampler2D tex,", "sample_catmull_rom(texture2D tex_t, sampler tex_s,")
        src = src.replace("texture(tex,", "texture(sampler2D(tex_t, tex_s),")
        for sname in list(samplers.keys()):
            src = re.sub(
                rf"\bsample_catmull_rom\s*\(\s*{re.escape(sname)}\s*,",
                f"sample_catmull_rom({sname}_tex, {sname}_smp,",
                src,
            )

    # Replace fixed-array sampler accesses like glow_tex[0] -> sampler2D(glow_tex_0_tex, glow_tex_smp).
    for aname, (stype, arr_len) in array_samplers.items():
        for i in range(arr_len):
            src = re.sub(
                rf"\b{re.escape(aname)}\s*\[\s*{i}\s*\]",
                f"{stype}({aname}_{i}_tex, {aname}_smp)",
                src,
            )

    # Replace uses of each combined sampler identifier in expressions.
    if samplers:
        names_alt = "|".join(re.escape(n) for n in sorted(samplers.keys(), key=len, reverse=True))
        use_re = re.compile(rf"(?<!\.)\b({names_alt})\b")

        def _repl_use(m: re.Match[str]) -> str:
            name = m.group(1)
            stype = samplers[name]
            return f"{stype}({name}_tex, {name}_smp)"

        new_lines: list[str] = []
        for line in src.splitlines(keepends=True):
            stripped = line.lstrip()
            if stripped.startswith("//") or stripped.startswith("#"):
                new_lines.append(line)
                continue
            code_part, sep, comment_part = line.partition("//")
            code_part = use_re.sub(_repl_use, code_part)
            new_lines.append(code_part + sep + comment_part)
        src = "".join(new_lines)

    # WGSL has no built-in isnan()/isinf(); replace with IEEE-754 bitcast helpers when used.
    if re.search(r"\b(?:isnan|isinf)\s*\(", src):
        helpers = (
            "bool wgsl_isnan(float v) { return (floatBitsToUint(v) & 0x7FFFFFFFu) > 0x7F800000u; }\n"
            "bool wgsl_isinf(float v) { return (floatBitsToUint(v) & 0x7FFFFFFFu) == 0x7F800000u; }\n"
            "bvec3 wgsl_isnan(vec3 v) { return bvec3(wgsl_isnan(v.x), wgsl_isnan(v.y), wgsl_isnan(v.z)); }\n"
            "bvec3 wgsl_isinf(vec3 v) { return bvec3(wgsl_isinf(v.x), wgsl_isinf(v.y), wgsl_isinf(v.z)); }\n"
        )
        src = re.sub(r"\bisnan\s*\(", "wgsl_isnan(", src)
        src = re.sub(r"\bisinf\s*\(", "wgsl_isinf(", src)
        src = re.sub(r"^(#version\s+\d+[^\n]*\n)", r"\1" + helpers, src, count=1, flags=re.M)

    return src


def compile_one(naga: str, shader_name: str, out_dir: pathlib.Path, debug_dir: pathlib.Path | None) -> tuple[bool, str]:
    src_path = SHADERS_DIR / shader_name
    stage = "vert" if shader_name.endswith(".vert") else "frag"
    rewritten = rewrite_glsl_for_webgpu(src_path.read_text(encoding="utf-8"), SHADERS_DIR)

    if debug_dir is not None:
        debug_dir.mkdir(parents=True, exist_ok=True)
        glsl_tmp = debug_dir / shader_name
        glsl_tmp.write_text(rewritten, encoding="utf-8")
    else:
        tmp_f = tempfile.NamedTemporaryFile(mode="w", suffix=src_path.suffix, delete=False, encoding="utf-8")
        tmp_f.write(rewritten)
        tmp_f.close()
        glsl_tmp = pathlib.Path(tmp_f.name)

    wgsl_out = out_dir / (shader_name + ".wgsl")
    out_dir.mkdir(parents=True, exist_ok=True)

    try:
        r1 = subprocess.run(
            [naga, "--input-kind", "glsl", "--shader-stage", stage, str(glsl_tmp), str(wgsl_out)],
            capture_output=True,
            text=True,
        )
        if r1.returncode != 0:
            err = (r1.stderr or r1.stdout).strip()
            return False, f"compile failed:\n{err}"

        # Re-validate generated WGSL strictly.
        r2 = subprocess.run([naga, str(wgsl_out)], capture_output=True, text=True)
        if r2.returncode != 0:
            err = (r2.stderr or r2.stdout).strip()
            return False, f"wgsl validation failed:\n{err}"

        wgsl_text = wgsl_out.read_text(encoding="utf-8")
        if "var<immediate>" in wgsl_text:
            return False, "generated WGSL contains non-standard var<immediate>"

        # Vulkan GLSL uses Y-down clip space while WebGPU NDC is Y-up.
        # Negating gl_Position.y right after main_1() in every vertex entry point
        # preserves exact screen coordinates, UV orientation, and triangle winding
        # across all 3D, sky, post, and UI shaders.
        if stage == "vert":
            patched = re.sub(
                r"(\bmain_1\s*\(\s*\)\s*;)",
                r"\1\n    gl_Position.y = -(gl_Position.y);",
                wgsl_text,
                count=1,
            )
            if patched == wgsl_text:
                return False, "failed to inject WebGPU Y-flip in vertex entry point"
            wgsl_out.write_text(patched, encoding="utf-8")
            wgsl_text = patched

            r3 = subprocess.run([naga, str(wgsl_out)], capture_output=True, text=True)
            if r3.returncode != 0:
                err = (r3.stderr or r3.stdout).strip()
                return False, f"post-flip wgsl validation failed:\n{err}"

        if stage == "frag":
            # Standard WGSL 1.0 directive allowing Vulkan-style textureSample / dpdx / dpdy
            # inside per-fragment branches (identical to SPIR-V / Metal / HLSL semantics).
            patched = "diagnostic(off, derivative_uniformity);\n\n" + wgsl_text
            wgsl_out.write_text(patched, encoding="utf-8")
            wgsl_text = patched

            r3 = subprocess.run([naga, str(wgsl_out)], capture_output=True, text=True)
            if r3.returncode != 0:
                err = (r3.stderr or r3.stdout).strip()
                return False, f"post-diagnostic wgsl validation failed:\n{err}"

        return True, f"{len(wgsl_text)} B"
    finally:
        if debug_dir is None and glsl_tmp.exists():
            glsl_tmp.unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser(description="Compile Shift Engine raster shaders to WebGPU WGSL.")
    parser.add_argument("--naga", default=shutil.which("naga") or "naga", help="Path to naga CLI")
    parser.add_argument("--out-dir", type=pathlib.Path, default=PREBUILT_WGSL_DIR)
    parser.add_argument("--debug-glsl-dir", type=pathlib.Path, default=None)
    parser.add_argument("--only", nargs="*", help="Only compile specific shader filenames")
    args = parser.parse_args()

    shaders = args.only if args.only else WEBGPU_SHADERS
    ok = 0
    fail = 0
    for s in shaders:
        success, info = compile_one(args.naga, s, args.out_dir, args.debug_glsl_dir)
        if success:
            ok += 1
            print(f"[wgsl] OK   {s:26s} ({info})")
        else:
            fail += 1
            print(f"[wgsl] FAIL {s:26s}: {info}", file=sys.stderr)
    print(f"[wgsl] summary: {ok} ok, {fail} failed")
    return 0 if fail == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
