#!/usr/bin/env python3
"""C++20 code quality & anti-monolith enforcement ratchet for shift-engine.

Zero-dependency Python 3.12+ static analyzer and monotonic baseline enforcer.

Modes:
  --init-baseline             Scan repo and generate config/code-quality-baseline.json
  --tighten                   Shrink baseline entries downward (never upward) and graduate clean files
  --files <paths...>          Check specific files against ceilings + baseline
  --staged [--auto-tighten]   Check staged C++ files (and tighten+restage baseline when shrinking)
  --hook-stdin                Claude/agent PostToolUse hook: reads tool JSON from stdin (<50 ms)
  --ci                        Full-repo check across apps/, games/, libs/, tests/
  --verify-baseline <ref>     Fail if config/code-quality-baseline.json increased or added files vs <ref>
  --self-test                 Run deterministic synthetic unit tests
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
BASELINE_REL = "config/code-quality-baseline.json"
BASELINE_PATH = ROOT / BASELINE_REL
GUARDRAILS_REL = "config/parity-guardrails.json"
GUARDRAILS_PATH = ROOT / GUARDRAILS_REL

SCAN_ROOTS = ("apps/", "games/", "libs/", "tests/")
IMPL_EXTS = {".cpp", ".mm"}
HEADER_EXTS = {".h", ".hpp", ".inl"}
ALL_EXTS = IMPL_EXTS | HEADER_EXTS

DEFAULT_CEILINGS: dict[str, int] = {
    "cpp_max_loc": 750,
    "test_cpp_max_loc": 800,
    "header_max_loc": 400,
    "func_max_loc": 120,
    "capture_all_lambda_max_loc": 30,
    "max_nesting_depth": 5,
    "header_max_includes": 15,
}
SOFT_WARN_LOC = 600
SLACK_LIMIT_LOC = 25

DEFAULT_GENERATED_FILES = [
    "libs/rhi/src/rhi_modern_shaders_spv.h",
]
DEFAULT_C_ABI_HEADERS = [
    "libs/cars/include/cars/shift_mod_api.h",
]

CANONICAL_HELPER_HEADERS = {
    "libs/core/include/shift/core/string_utils.h",
    "libs/core/include/shift/core/io_utils.h",
}

DUPLICATE_HELPER_NAMES = {
    "lower_ascii",
    "upper_ascii",
    "to_lower_ascii",
    "to_upper_ascii",
    "lower_copy",
    "upper_copy",
    "audio_host_lower_ascii",
    "ends_with_ci",
    "trim_ascii",
    "json_escape",
    "strip_xml_comments",
    "read_file_prefix",
    "read_entire_file",
    "load_file_bytes",
}

SHARED_ENGINE_SUBDIRS = (
    "apps/carview/render/",
    "apps/carview/audio/",
    "apps/carview/fmv/",
    "apps/carview/ui/",
    "apps/carview/screens/",
    "apps/carview/runtime/",
)

SHARED_ENGINE_BRAND_FREE_PREFIXES = SHARED_ENGINE_SUBDIRS + (
    "libs/core/",
    "libs/vfs/",
    "libs/rhi/",
    "libs/audio/",
    "libs/catalog/",
    "libs/cars/",
    "libs/drive/",
    "libs/ui/",
    "libs/world/",
)

FORBIDDEN_BRAND_TABLE_RE = re.compile(r"\b(?:kMarqueRules|kBrandRules|kCarBrandTable)\b")
BRAND_LITERAL_RE = re.compile(
    r'"[^"]*\b(?:Ferrari|Lamborghini|Porsche|Koenigsegg|Bugatti|Pagani|Maserati|McLaren|'
    r'Aston Martin|Chevrolet|Subaru|Nissan|Toyota|Mitsubishi|Mercedes|Dodge|Honda)\b[^"]*"'
)

FORBIDDEN_SYNTHETIC_FMV_RE = re.compile(r"\brender_cinema_presentation_frame\b")
FORBIDDEN_OPEN_SYNTHETIC_CALL_RE = re.compile(r"\bopen_synthetic\s*\(")
OPEN_SYNTHETIC_DECL_RE = re.compile(r"\bvoid\s+(?:[A-Za-z_][A-Za-z0-9_:]*::)?open_synthetic\s*\(")
FORBIDDEN_FTUE_CPP_SHORTCUT_RE = re.compile(r"\bFtueStepKind::k(?:JumpStage|TriggerEvent)\b")
FORBIDDEN_FTUE_SCRIPT_VERB_RE = re.compile(r"^\s*(jump_stage|trigger_event)\b", re.IGNORECASE)

# Q020: Anti-slice-overfitting, fake sleep timers, and synthetic oscillator stingers in non-test C++.
FORBIDDEN_SLICE_REF_RE = re.compile(
    r"\.xpad\.json|\bslice[0-9]+_(?!runtime\b|modded_save\b)|\bfh2:slice[0-9]+\b",
    re.IGNORECASE,
)
FORBIDDEN_FAKE_TIMER_RE = re.compile(r"\bk[A-Za-z0-9_]*(?:Load|Save)Sec\b")
FORBIDDEN_SYNTH_STINGER_RE = re.compile(r"\b(?:std::)?sinf?\s*\([^)]*phase", re.IGNORECASE)
PARITY_SLICE_INDEX_RE = re.compile(r"^slice([0-9]+)_", re.IGNORECASE)

PARITY_GATE_HIGHER_IS_STRICTER = ("min_mean_ms_ssim", "min_audio_envelope_corr")
PARITY_GATE_LOWER_IS_STRICTER = ("max_mean_delta_e00", "max_lufs_delta_db", "max_audio_octave_delta_db")

FORBIDDEN_SHARED_ENGINE_INCLUDE_RE = re.compile(
    r"^(?:fh1data/|cars/sources\.h$|sqlite3\.h$|titles/(?!shared/))", re.IGNORECASE
)
FORBIDDEN_TITLE_BRANCH_RE = re.compile(
    r'(?:==|!=)\s*"(?:fh1|fh2|fm3|fm4|demo_arcade)"|\bis_(?:fh1|fh2|fm3|fm4|demo_arcade)\s*\('
)

FORBIDDEN_LIB_PUBLIC_INCLUDE_RE = re.compile(
    r"^(?:SDL3/|vulkan/|volk\.h$|d3d12\.h$|windows\.h$)", re.IGNORECASE
)
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')
PRAGMA_ONCE_RE = re.compile(r"^\s*#\s*pragma\s+once\b")
IFNDEF_RE = re.compile(r"^\s*#\s*ifndef\s+([A-Za-z_][A-Za-z0-9_]*)")
DEFINE_RE = re.compile(r"^\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)")

# Lexer regex: order matters (raw strings and digit separators before normal strings/chars).
LEX_RE = re.compile(
    r"//[^\n]*"
    r"|/\*[\s\S]*?\*/"
    r'|(?:u8|[uUL])?R"(?P<rd>[^()\\\s]{0,16})\([\s\S]*?\)(?P=rd)"'
    r'|(?:u8|[uUL])?"(?:\\.|[^"\\\n])*"'
    r"|[0-9][0-9a-zA-Z_']*'[0-9a-zA-Z_']*"
    r"|(?:u8|[uUL])?'(?:\\.|[^'\\\n])*'"
)

TOKEN_RE = re.compile(
    r"->|::|&&|[{}()\[\];:,=<>&]|~?[A-Za-z_][A-Za-z0-9_]*"
)

TODO_WORD_RE = re.compile(r"\b(TODO|FIXME|HACK|XXX)\b")
VALID_TODO_RE = re.compile(r"\bTODO\([A-Za-z0-9_#-]+\):")

EMPTY_CATCH_RE = re.compile(r"\bcatch\s*\([^)]*\)\s*\{\s*\}")

CONTROL_PAREN_KEYWORDS = {"if", "for", "while", "switch", "catch"}
CONTROL_BARE_KEYWORDS = {"else", "do", "try"}
TYPE_KEYWORDS = {"struct", "class", "union", "enum"}
LAMBDA_PRE_KEYWORDS = {
    "return",
    "co_return",
    "co_yield",
    "throw",
    "case",
    "else",
    "do",
    "delete",
    "new",
    "not",
    "and",
    "or",
}
LAMBDA_SPECIFIERS = {"mutable", "constexpr", "consteval", "static", "noexcept"}
FUNC_TRAILING_QUALIFIERS = {"const", "volatile", "override", "final", "noexcept", "mutable"}

BASELINE_NUMERIC_KEYS = (
    "max_loc",
    "max_func_loc",
    "max_capture_lambda_loc",
    "max_nesting",
    "max_includes",
    "relative_includes",
    "raw_new_delete",
    "empty_catches",
    "duplicate_helpers",
)


@dataclass
class SpanInfo:
    name: str
    start_line: int
    end_line: int

    @property
    def loc(self) -> int:
        return max(1, self.end_line - self.start_line + 1)


@dataclass
class FileMetrics:
    rel_path: str
    is_header: bool
    is_test: bool
    is_generated: bool
    loc: int
    functions: list[SpanInfo] = field(default_factory=list)
    capture_all_lambdas: list[SpanInfo] = field(default_factory=list)
    max_nesting: int = 0
    max_nesting_line: int = 0
    include_count: int = 0
    relative_includes: list[tuple[int, str]] = field(default_factory=list)
    forbidden_lib_includes: list[tuple[int, str]] = field(default_factory=list)
    has_pragma_once: bool = False
    has_include_guard: bool = False
    raw_new_delete_lines: list[tuple[int, str]] = field(default_factory=list)
    empty_catch_lines: list[int] = field(default_factory=list)
    bare_todo_lines: list[tuple[int, str]] = field(default_factory=list)
    duplicate_helper_lines: list[tuple[int, str]] = field(default_factory=list)
    forbidden_shared_engine_includes: list[tuple[int, str]] = field(default_factory=list)
    forbidden_title_branch_lines: list[tuple[int, str]] = field(default_factory=list)
    forbidden_brand_table_lines: list[tuple[int, str]] = field(default_factory=list)
    forbidden_synthetic_fmv_lines: list[tuple[int, str]] = field(default_factory=list)
    anti_fake_glue_lines: list[tuple[int, str]] = field(default_factory=list)

    @property
    def max_func_loc(self) -> int:
        return max((f.loc for f in self.functions), default=0)

    @property
    def max_capture_lambda_loc(self) -> int:
        return max((lam.loc for lam in self.capture_all_lambdas), default=0)


@dataclass
class ScopeFrame:
    kind: str  # namespace, extern, type, function, lambda, control, block, init
    name: str
    start_line: int
    capture_all: bool = False
    saved_pending: list[tuple[str, int]] = field(default_factory=list)
    paren_depth: int = 0
    bracket_depth: int = 0


def normalize_rel(path: Path, root: Path = ROOT) -> str | None:
    try:
        rel = path.resolve().relative_to(root.resolve()).as_posix()
    except ValueError:
        return None
    return rel


def is_scannable(rel_path: str) -> bool:
    if not rel_path.startswith(SCAN_ROOTS):
        return False
    suffix = Path(rel_path).suffix.lower()
    return suffix in ALL_EXTS


def strip_comments_and_strings(text: str) -> tuple[str, list[tuple[int, int, str]]]:
    """Strip C++20 comments, raw strings, strings, and char literals while preserving newlines.

    Returns (stripped_code, comments) where each comment is (start_line, end_line, text).
    """
    comments: list[tuple[int, int, str]] = []
    # Precompute newline offsets via running count for O(N) line tracking.
    out_parts: list[str] = []
    last_end = 0
    cur_line = 1

    for m in LEX_RE.finditer(text):
        start, end = m.span()
        gap = text[last_end:start]
        out_parts.append(gap)
        cur_line += gap.count("\n")

        tok = m.group(0)
        nl_count = tok.count("\n")
        start_line = cur_line
        end_line = cur_line + nl_count

        if tok.startswith("//"):
            comments.append((start_line, end_line, tok))
            out_parts.append(" ")
        elif tok.startswith("/*"):
            comments.append((start_line, end_line, tok))
            out_parts.append("\n" * nl_count + " ")
        elif tok[0].isdigit():
            # Numeric literal with C++14 digit separators: preserve verbatim.
            out_parts.append(tok)
        elif tok.endswith("'"):
            out_parts.append("''")
        else:
            # Raw or regular string literal: replace with empty string preserving newlines.
            out_parts.append('""' + "\n" * nl_count)

        cur_line = end_line
        last_end = end

    out_parts.append(text[last_end:])
    return "".join(out_parts), comments


def _match_open_back(tokens: list[tuple[str, int]], close_idx: int, open_ch: str, close_ch: str) -> int:
    depth = 0
    for i in range(close_idx, -1, -1):
        t = tokens[i][0]
        if t == close_ch:
            depth += 1
        elif t == open_ch:
            depth -= 1
            if depth == 0:
                return i
    return -1


def _detect_lambda(pending: list[tuple[str, int]]) -> tuple[bool, bool, int]:
    """Detect if tokens immediately before `{` form a C++20 lambda introducer.

    Returns (is_lambda, is_capture_all, start_line).
    """
    if not pending:
        return False, False, 0

    idx = len(pending) - 1

    # Handle trailing `-> return_type` at top level (outside parens/brackets).
    depth_p = 0
    depth_b = 0
    for i in range(len(pending) - 1, -1, -1):
        t = pending[i][0]
        if t == ")":
            depth_p += 1
        elif t == "(":
            depth_p -= 1
        elif t == "]":
            depth_b += 1
        elif t == "[":
            depth_b -= 1
        elif t == "->" and depth_p == 0 and depth_b == 0:
            idx = i - 1
            break

    # Skip optional specifiers before `{` or `->`: mutable, constexpr, consteval, static, noexcept(...)
    while idx >= 0:
        t = pending[idx][0]
        if t in LAMBDA_SPECIFIERS:
            idx -= 1
            continue
        if t == ")":
            open_p = _match_open_back(pending, idx, "(", ")")
            if open_p > 0 and pending[open_p - 1][0] == "noexcept":
                idx = open_p - 2
                continue
        if t == "]":
            # Possible C++ attribute [[nodiscard]]
            open_b = _match_open_back(pending, idx, "[", "]")
            if open_b > 0 and pending[open_b - 1][0] == "[" and idx > 0 and pending[idx - 1][0] == "]":
                outer_open = _match_open_back(pending, idx, "[", "]")
                if outer_open >= 0 and outer_open + 1 < idx and pending[outer_open + 1][0] == "[":
                    idx = outer_open - 1
                    continue
        break

    # Optional parameter list `(...)`
    if idx >= 0 and pending[idx][0] == ")":
        open_p = _match_open_back(pending, idx, "(", ")")
        if open_p < 0:
            return False, False, 0
        idx = open_p - 1

    # Optional C++20 template parameter list `<...>`
    if idx >= 0 and pending[idx][0] == ">":
        open_a = _match_open_back(pending, idx, "<", ">")
        if open_a >= 0:
            idx = open_a - 1

    # Must now land on closing `]` of capture list
    if idx < 0 or pending[idx][0] != "]":
        return False, False, 0

    open_b = _match_open_back(pending, idx, "[", "]")
    if open_b < 0:
        return False, False, 0

    # Ensure `[` is not a subscript on an identifier/expression.
    if open_b > 0:
        prev_tok = pending[open_b - 1][0]
        if prev_tok in (")", "]"):
            return False, False, 0
        if (prev_tok[0].isalpha() or prev_tok[0] == "_") and prev_tok not in LAMBDA_PRE_KEYWORDS:
            return False, False, 0

    # Inspect capture clause between open_b and idx.
    inner = [pending[k][0] for k in range(open_b + 1, idx)]
    capture_all = False
    if inner:
        if inner[0] == "=":
            capture_all = True
        elif inner[0] == "&" and (len(inner) == 1 or inner[1] == ","):
            capture_all = True

    return True, capture_all, pending[open_b][1]


def _is_control_header(pending: list[tuple[str, int]]) -> bool:
    if not pending:
        return False
    last_tok = pending[-1][0]
    if last_tok in CONTROL_BARE_KEYWORDS:
        return True
    if last_tok == ")":
        open_p = _match_open_back(pending, len(pending) - 1, "(", ")")
        if open_p > 0:
            kw_idx = open_p - 1
            if pending[kw_idx][0] == "constexpr" and kw_idx > 0:
                kw_idx -= 1
            if pending[kw_idx][0] in CONTROL_PAREN_KEYWORDS:
                return True
    return False


def _find_top_level_colon_after_params(pending: list[tuple[str, int]]) -> int:
    """Return index of ctor-initializer `:` if a top-level `)` precedes `:`, else -1."""
    depth_p = 0
    depth_b = 0
    depth_a = 0
    saw_param_close = False
    for i, (t, _) in enumerate(pending):
        if t == "(":
            depth_p += 1
        elif t == ")":
            depth_p = max(0, depth_p - 1)
            if depth_p == 0 and depth_b == 0 and depth_a == 0:
                saw_param_close = True
        elif t == "[":
            depth_b += 1
        elif t == "]":
            depth_b = max(0, depth_b - 1)
        elif t == "<":
            depth_a += 1
        elif t == ">" and depth_a > 0:
            depth_a -= 1
        elif t == ":" and depth_p == 0 and depth_b == 0 and depth_a == 0 and saw_param_close:
            return i
    return -1


def _detect_function_header(pending: list[tuple[str, int]]) -> tuple[bool, str, int]:
    """Check if `pending` at namespace/type/global scope is a function/method definition header.

    Returns (is_func, func_name, start_line).
    """
    if not pending:
        return False, "", 0

    # Strip constructor member initializer list `: member(x), ...` if present.
    colon_idx = _find_top_level_colon_after_params(pending)
    header = pending[:colon_idx] if colon_idx >= 0 else pending

    # Strip trailing `-> ReturnType` at top level.
    depth_p = 0
    depth_b = 0
    for i in range(len(header) - 1, -1, -1):
        t = header[i][0]
        if t == ")":
            depth_p += 1
        elif t == "(":
            depth_p -= 1
        elif t == "]":
            depth_b += 1
        elif t == "[":
            depth_b -= 1
        elif t == "->" and depth_p == 0 and depth_b == 0:
            header = header[:i]
            break

    # Strip trailing qualifiers: const, volatile, override, final, noexcept(...), &, &&, requires ...
    idx = len(header) - 1
    while idx >= 0:
        t = header[idx][0]
        if t in FUNC_TRAILING_QUALIFIERS or t in ("&", "&&"):
            idx -= 1
            continue
        if t == ")":
            open_p = _match_open_back(header, idx, "(", ")")
            if open_p > 0 and header[open_p - 1][0] == "noexcept":
                idx = open_p - 2
                continue
        break

    if idx < 0 or header[idx][0] != ")":
        return False, "", 0

    open_p = _match_open_back(header, idx, "(", ")")
    if open_p <= 0:
        return False, "", 0

    # Reject variable/array initialization with top-level `=` before `(` (unless `operator=`).
    depth_a = 0
    for i in range(open_p):
        t = header[i][0]
        if t == "<":
            depth_a += 1
        elif t == ">" and depth_a > 0:
            depth_a -= 1
        elif t == "=" and depth_a == 0:
            if i == 0 or header[i - 1][0] != "operator":
                return False, "", 0

    # Extract function name immediately preceding `(`.
    name_end = open_p - 1
    # Skip template argument list on function name if present (e.g. `foo<int>(...)`).
    if name_end >= 0 and header[name_end][0] == ">":
        open_a = _match_open_back(header, name_end, "<", ">")
        if open_a > 0:
            name_end = open_a - 1

    if name_end < 0:
        return False, "", 0

    # Check if this is `operator ...`
    name_start = name_end
    for back in range(max(0, name_end - 3), name_end + 1):
        if header[back][0] == "operator":
            name_start = back
            break

    # Include `Class::` prefix if present.
    while name_start >= 2 and header[name_start - 1][0] == "::":
        name_start -= 2
        if name_start >= 0 and header[name_start][0] == ">":
            open_a = _match_open_back(header, name_start, "<", ">")
            if open_a > 0:
                name_start = open_a - 1

    name_tokens = [header[k][0] for k in range(name_start, name_end + 1)]
    name = "".join(name_tokens)
    if not name or name in CONTROL_PAREN_KEYWORDS:
        return False, "", 0

    # Start line: first token of the signature (skipping leading `template<...>` if multi-line? No, signature start).
    start_line = header[0][1]
    return True, name, start_line


def _is_type_header(pending: list[tuple[str, int]]) -> bool:
    if not pending:
        return False
    # Check for top-level struct/class/union/enum without a top-level `(` parameter list.
    depth_p = 0
    depth_a = 0
    saw_type_kw = False
    for t, _ in pending:
        if t == "(":
            depth_p += 1
            if not saw_type_kw:
                return False
            return False  # `struct Foo bar() {` is a function returning struct Foo
        elif t == ")":
            depth_p = max(0, depth_p - 1)
        elif t == "<":
            depth_a += 1
        elif t == ">" and depth_a > 0:
            depth_a -= 1
        elif depth_p == 0 and depth_a == 0:
            if t == "=":
                return False  # `struct Foo x = { ... };`
            if t in TYPE_KEYWORDS:
                saw_type_kw = True
    return saw_type_kw


def _is_namespace_or_extern(pending: list[tuple[str, int]]) -> str | None:
    if not pending:
        return None
    for t, _ in pending[:3]:
        if t == "namespace":
            return "namespace"
        if t == "extern":
            return "extern"
    return None


def _count_raw_new_delete(code_lines: list[str]) -> list[tuple[int, str]]:
    """Find raw `new` / `delete` expressions (excluding placement new, = delete, operator new/delete)."""
    hits: list[tuple[int, str]] = []
    kw_re = re.compile(r"\b(new|delete)\b")
    for line_no, line in enumerate(code_lines, 1):
        if "new" not in line and "delete" not in line:
            continue
        for m in kw_re.finditer(line):
            kw = m.group(1)
            before = line[: m.start()].rstrip()
            after = line[m.end() :].lstrip()

            # Exclude member access `.new`, `->new`, `.delete`, `->delete`, or qualified `foo::new` (keep `::new`).
            if before.endswith(".") or before.endswith("->"):
                continue
            if re.search(r"[A-Za-z0-9_]\s*::\s*$", before):
                continue
            # Exclude `operator new` / `operator delete`
            if re.search(r"\boperator\s*$", before):
                continue
            if kw == "delete":
                # Exclude `= delete` (deleted functions)
                if before.endswith("="):
                    continue
                hits.append((line_no, "delete"))
            else:
                # Exclude placement `new (...)`
                if after.startswith("("):
                    continue
                # Exclude identifier-like usage in macro/template names already excluded by \b
                hits.append((line_no, "new"))
    return hits


def analyze_source(rel_path: str, raw_bytes: bytes, generated_files: set[str]) -> FileMetrics:
    text = raw_bytes.decode("utf-8", errors="replace")
    raw_lines = raw_bytes.splitlines()
    loc = len(raw_lines)
    ext = Path(rel_path).suffix.lower()
    is_header = ext in HEADER_EXTS
    is_test = rel_path.startswith("tests/")

    first_lines = "\n".join(text.splitlines()[:10])
    is_generated = rel_path in generated_files and "// Auto-generated" in first_lines

    metrics = FileMetrics(
        rel_path=rel_path,
        is_header=is_header,
        is_test=is_test,
        is_generated=is_generated,
        loc=loc,
    )

    # Pass 1: Preprocessor scan on raw lines (fast, handles #include, #pragma once, #ifndef/#define).
    text_lines = text.splitlines()
    ifndef_macro: str | None = None
    has_define_match = False
    is_public_lib_header = (
        rel_path.startswith("libs/")
        and "/include/" in rel_path
        and not rel_path.startswith("libs/rhi/")
    )
    is_shared_engine_file = rel_path.startswith(SHARED_ENGINE_SUBDIRS)
    is_brand_free_engine_file = rel_path.startswith(SHARED_ENGINE_BRAND_FREE_PREFIXES)
    is_title_audio_file = (
        (rel_path.startswith("games/") or rel_path.startswith("apps/carview/titles/"))
        and ("audio" in Path(rel_path).name.lower() or "stinger" in Path(rel_path).name.lower())
    )
    distinct_brand_literals: set[str] = set()
    first_brand_literal_line = 0

    for line_no, raw_line in enumerate(text_lines, 1):
        if PRAGMA_ONCE_RE.match(raw_line):
            metrics.has_pragma_once = True
        if ifndef_macro is None:
            m_if = IFNDEF_RE.match(raw_line)
            if m_if:
                ifndef_macro = m_if.group(1)
        elif not has_define_match:
            m_def = DEFINE_RE.match(raw_line)
            if m_def and m_def.group(1) == ifndef_macro:
                has_define_match = True

        no_line_comment = raw_line.split("//", 1)[0]
        m_inc = INCLUDE_RE.match(raw_line)
        if m_inc:
            inc_path = m_inc.group(2)
            metrics.include_count += 1
            if "../" in inc_path or "..\\" in inc_path:
                metrics.relative_includes.append((line_no, inc_path))
            if is_public_lib_header and FORBIDDEN_LIB_PUBLIC_INCLUDE_RE.match(inc_path):
                metrics.forbidden_lib_includes.append((line_no, inc_path))
            if is_shared_engine_file and FORBIDDEN_SHARED_ENGINE_INCLUDE_RE.match(inc_path):
                metrics.forbidden_shared_engine_includes.append((line_no, inc_path))
        else:
            if is_shared_engine_file:
                m_tb = FORBIDDEN_TITLE_BRANCH_RE.search(no_line_comment)
                if m_tb:
                    metrics.forbidden_title_branch_lines.append((line_no, m_tb.group(0)))
            if is_brand_free_engine_file:
                m_bt = FORBIDDEN_BRAND_TABLE_RE.search(no_line_comment)
                if m_bt:
                    metrics.forbidden_brand_table_lines.append((line_no, m_bt.group(0)))
                for m_bl in BRAND_LITERAL_RE.finditer(no_line_comment):
                    if not first_brand_literal_line:
                        first_brand_literal_line = line_no
                    distinct_brand_literals.add(m_bl.group(0).lower())
            if not is_test:
                m_sf = FORBIDDEN_SYNTHETIC_FMV_RE.search(no_line_comment)
                if m_sf:
                    metrics.forbidden_synthetic_fmv_lines.append((line_no, m_sf.group(0)))
                if FORBIDDEN_OPEN_SYNTHETIC_CALL_RE.search(no_line_comment) and not OPEN_SYNTHETIC_DECL_RE.search(
                    no_line_comment
                ):
                    metrics.forbidden_synthetic_fmv_lines.append((line_no, "open_synthetic(...)"))
            m_ft = FORBIDDEN_FTUE_CPP_SHORTCUT_RE.search(no_line_comment)
            if m_ft:
                metrics.forbidden_synthetic_fmv_lines.append((line_no, m_ft.group(0)))

        # Q020: Check raw lines (including comments) for slice overfitting, fake timers, and sine-wave audio.
        if not is_test:
            m_sr = FORBIDDEN_SLICE_REF_RE.search(raw_line)
            if m_sr:
                metrics.anti_fake_glue_lines.append((line_no, f"slice/timeline ref `{m_sr.group(0)}`"))
            m_tm = FORBIDDEN_FAKE_TIMER_RE.search(no_line_comment)
            if m_tm:
                metrics.anti_fake_glue_lines.append((line_no, f"fake sleep timer `{m_tm.group(0)}`"))
            if is_title_audio_file:
                m_sy = FORBIDDEN_SYNTH_STINGER_RE.search(no_line_comment)
                if m_sy:
                    metrics.anti_fake_glue_lines.append((line_no, "synthetic sine-wave audio oscillator"))

    if is_brand_free_engine_file and len(distinct_brand_literals) >= 3:
        metrics.forbidden_brand_table_lines.append(
            (first_brand_literal_line, f"{len(distinct_brand_literals)} hardcoded marque literals")
        )

    metrics.has_include_guard = bool(ifndef_macro and has_define_match)

    if is_generated:
        return metrics

    # Pass 2: Strip comments, raw strings, strings, and char literals.
    stripped, comments = strip_comments_and_strings(text)

    # Check Q010: bare TODO/FIXME/HACK/XXX in comments.
    for start_line, _end_line, ctext in comments:
        for offset, cline in enumerate(ctext.splitlines()):
            for m in TODO_WORD_RE.finditer(cline):
                word = m.group(1)
                if word == "TODO" and VALID_TODO_RE.match(cline[m.start() :]):
                    continue
                metrics.bare_todo_lines.append((start_line + offset, word))

    # Build comment line set for Q009 empty catch justification check.
    comment_lines: set[int] = set()
    for s_ln, e_ln, _ in comments:
        for ln in range(s_ln, e_ln + 1):
            comment_lines.add(ln)

    # Pass 3: Strip preprocessor directive lines (including `\` continuations) while tracking #if/#else/#endif.
    stripped_lines = stripped.splitlines()
    code_lines: list[str] = []
    pp_events: dict[int, str] = {}  # 1-based line_no -> 'if' | 'else' | 'endif' | 'if0'
    in_pp_cont = False
    skip_if0_depth = 0

    for line_no, sline in enumerate(stripped_lines, 1):
        if in_pp_cont:
            code_lines.append("")
            in_pp_cont = sline.rstrip().endswith("\\")
            continue

        lstr = sline.lstrip()
        if lstr.startswith("#"):
            code_lines.append("")
            in_pp_cont = sline.rstrip().endswith("\\")
            directive = lstr[1:].lstrip()
            if re.match(r"if\s+0\b", directive):
                if skip_if0_depth > 0:
                    skip_if0_depth += 1
                else:
                    skip_if0_depth = 1
                    pp_events[line_no] = "if0"
            elif re.match(r"(?:if|ifdef|ifndef)\b", directive):
                if skip_if0_depth > 0:
                    skip_if0_depth += 1
                else:
                    pp_events[line_no] = "if"
            elif re.match(r"(?:else|elif)\b", directive):
                if skip_if0_depth == 1:
                    skip_if0_depth = 0
                elif skip_if0_depth == 0:
                    pp_events[line_no] = "else"
            elif re.match(r"endif\b", directive):
                if skip_if0_depth > 0:
                    skip_if0_depth -= 1
                else:
                    pp_events[line_no] = "endif"
            continue

        if skip_if0_depth > 0:
            code_lines.append("")
        else:
            code_lines.append(sline)

    # Pass 4: Q008 raw new/delete check on stripped code lines.
    metrics.raw_new_delete_lines = _count_raw_new_delete(code_lines)

    # Pass 5: Q009 uncommented empty catch (...) {} check.
    joined_code = "\n".join(code_lines)
    for m in EMPTY_CATCH_RE.finditer(joined_code):
        start_ln = joined_code.count("\n", 0, m.start()) + 1
        end_ln = joined_code.count("\n", 0, m.end()) + 1
        # Check if any comment exists within the catch block lines (including opening/closing brace lines).
        has_reason = any(ln in comment_lines for ln in range(start_ln, end_ln + 1))
        if not has_reason:
            metrics.empty_catch_lines.append(start_ln)

    # Pass 6: Brace-scope analyzer for Q003 (functions), Q004 (capture-all lambdas),
    # Q005 (control-flow nesting depth), and Q013 (duplicate helper definitions).
    scope_stack: list[ScopeFrame] = []
    pp_snapshots: list[list[ScopeFrame]] = []
    pending: list[tuple[str, int]] = []
    paren_depth = 0
    bracket_depth = 0

    def in_callable() -> bool:
        return any(f.kind in ("function", "lambda") for f in scope_stack)

    def current_control_depth() -> int:
        return sum(1 for f in scope_stack if f.kind == "control")

    def enclosing_kind() -> str | None:
        return scope_stack[-1].kind if scope_stack else None

    for line_no, line in enumerate(code_lines, 1):
        ev = pp_events.get(line_no)
        if ev == "if":
            pp_snapshots.append([
                ScopeFrame(
                    kind=f.kind,
                    name=f.name,
                    start_line=f.start_line,
                    capture_all=f.capture_all,
                    paren_depth=f.paren_depth,
                    bracket_depth=f.bracket_depth,
                )
                for f in scope_stack
            ])
        elif ev == "else":
            if pp_snapshots:
                scope_stack = [
                    ScopeFrame(
                        kind=f.kind,
                        name=f.name,
                        start_line=f.start_line,
                        capture_all=f.capture_all,
                        paren_depth=f.paren_depth,
                        bracket_depth=f.bracket_depth,
                    )
                    for f in pp_snapshots[-1]
                ]
                pending.clear()
                paren_depth = 0
                bracket_depth = 0
        elif ev == "endif":
            if pp_snapshots:
                pp_snapshots.pop()

        if not line.strip():
            continue

        for m in TOKEN_RE.finditer(line):
            tok = m.group(0)
            if tok == "(":
                paren_depth += 1
                pending.append((tok, line_no))
            elif tok == ")":
                paren_depth = max(0, paren_depth - 1)
                pending.append((tok, line_no))
            elif tok == "[":
                bracket_depth += 1
                pending.append((tok, line_no))
            elif tok == "]":
                bracket_depth = max(0, bracket_depth - 1)
                pending.append((tok, line_no))
            elif tok == ";":
                if paren_depth == 0 and bracket_depth == 0:
                    pending.clear()
                else:
                    pending.append((tok, line_no))
            elif tok == "{":
                enc = enclosing_kind()
                # Check if inside parens/brackets (only lambda or initializer possible)
                if paren_depth > 0 or bracket_depth > 0:
                    is_lam, cap_all, lam_line = _detect_lambda(pending)
                    if is_lam:
                        frame = ScopeFrame(
                            kind="lambda",
                            name="<lambda>",
                            start_line=lam_line,
                            capture_all=cap_all,
                            saved_pending=list(pending),
                            paren_depth=paren_depth,
                            bracket_depth=bracket_depth,
                        )
                    else:
                        frame = ScopeFrame(
                            kind="init",
                            name="<init>",
                            start_line=line_no,
                            saved_pending=list(pending),
                            paren_depth=paren_depth,
                            bracket_depth=bracket_depth,
                        )
                    scope_stack.append(frame)
                    pending.clear()
                    paren_depth = 0
                    bracket_depth = 0
                    continue

                # Top-level brace (paren_depth == 0, bracket_depth == 0)
                ns_ext = _is_namespace_or_extern(pending)
                if ns_ext is not None:
                    scope_stack.append(ScopeFrame(kind=ns_ext, name=ns_ext, start_line=line_no))
                    pending.clear()
                    continue

                is_lam, cap_all, lam_line = _detect_lambda(pending)
                if is_lam:
                    scope_stack.append(
                        ScopeFrame(kind="lambda", name="<lambda>", start_line=lam_line, capture_all=cap_all)
                    )
                    pending.clear()
                    continue

                if enc in (None, "namespace", "extern", "type"):
                    if _is_type_header(pending):
                        scope_stack.append(ScopeFrame(kind="type", name="<type>", start_line=line_no))
                        pending.clear()
                        continue

                    # Handle C++20 brace-init inside ctor member initializer list: `Foo() : a_{1}, b_{2} {`
                    colon_idx = _find_top_level_colon_after_params(pending)
                    if colon_idx >= 0 and pending:
                        last_t = pending[-1][0]
                        if last_t not in (")", "}"):
                            # This `{` is a member/base brace-initializer; preserve `pending`!
                            scope_stack.append(
                                ScopeFrame(
                                    kind="init",
                                    name="<ctor-init>",
                                    start_line=line_no,
                                    saved_pending=list(pending) + [("}", line_no)],
                                )
                            )
                            pending.clear()
                            continue

                    is_fn, fn_name, fn_line = _detect_function_header(pending)
                    if is_fn:
                        scope_stack.append(ScopeFrame(kind="function", name=fn_name, start_line=fn_line))
                        if rel_path not in CANONICAL_HELPER_HEADERS:
                            short_name = fn_name.rsplit("::", 1)[-1]
                            if short_name in DUPLICATE_HELPER_NAMES:
                                metrics.duplicate_helper_lines.append((fn_line, short_name))
                        pending.clear()
                        continue

                    scope_stack.append(ScopeFrame(kind="init", name="<init>", start_line=line_no))
                    pending.clear()
                    continue

                # Inside a function / lambda / control / block / init:
                if in_callable() and _is_control_header(pending):
                    scope_stack.append(ScopeFrame(kind="control", name="<control>", start_line=line_no))
                    depth = current_control_depth()
                    if depth > metrics.max_nesting:
                        metrics.max_nesting = depth
                        metrics.max_nesting_line = line_no
                    pending.clear()
                    continue

                if not pending:
                    scope_stack.append(ScopeFrame(kind="block", name="<block>", start_line=line_no))
                else:
                    scope_stack.append(ScopeFrame(kind="init", name="<init>", start_line=line_no))
                pending.clear()

            elif tok == "}":
                if scope_stack:
                    frame = scope_stack.pop()
                    if frame.kind == "function":
                        metrics.functions.append(SpanInfo(frame.name, frame.start_line, line_no))
                    elif frame.kind == "lambda" and frame.capture_all:
                        metrics.capture_all_lambdas.append(SpanInfo(frame.name, frame.start_line, line_no))

                    if frame.saved_pending:
                        pending = frame.saved_pending
                        paren_depth = frame.paren_depth
                        bracket_depth = frame.bracket_depth
                    else:
                        pending.clear()
                        paren_depth = 0
                        bracket_depth = 0
                else:
                    pending.clear()
                    paren_depth = 0
                    bracket_depth = 0
            else:
                pending.append((tok, line_no))

    return metrics


def loc_ceiling_for(metrics: FileMetrics, ceilings: dict[str, int]) -> int:
    if metrics.is_header:
        return ceilings["header_max_loc"]
    if metrics.is_test:
        return ceilings["test_cpp_max_loc"]
    return ceilings["cpp_max_loc"]


def build_baseline_entry(metrics: FileMetrics, ceilings: dict[str, int]) -> dict[str, int]:
    """Build a minimal baseline entry containing only metrics that exceed hard ceilings."""
    if metrics.is_generated:
        return {}
    entry: dict[str, int] = {}
    ceil_loc = loc_ceiling_for(metrics, ceilings)
    if metrics.loc > ceil_loc:
        entry["max_loc"] = metrics.loc
    if metrics.max_func_loc > ceilings["func_max_loc"]:
        entry["max_func_loc"] = metrics.max_func_loc
    if metrics.max_capture_lambda_loc > ceilings["capture_all_lambda_max_loc"]:
        entry["max_capture_lambda_loc"] = metrics.max_capture_lambda_loc
    if metrics.max_nesting > ceilings["max_nesting_depth"]:
        entry["max_nesting"] = metrics.max_nesting
    if metrics.is_header and metrics.include_count > ceilings["header_max_includes"]:
        entry["max_includes"] = metrics.include_count
    if metrics.relative_includes:
        entry["relative_includes"] = len(metrics.relative_includes)
    if metrics.raw_new_delete_lines:
        entry["raw_new_delete"] = len(metrics.raw_new_delete_lines)
    if metrics.empty_catch_lines:
        entry["empty_catches"] = len(metrics.empty_catch_lines)
    if metrics.duplicate_helper_lines:
        entry["duplicate_helpers"] = len(metrics.duplicate_helper_lines)
    return entry


def check_file_metrics(
    metrics: FileMetrics,
    baseline: dict[str, Any],
    *,
    guardrails: dict[str, Any] | None = None,
    auto_tighten: bool = False,
    check_slack: bool = False,
) -> tuple[list[str], list[str], bool]:
    """Validate one file against ceilings + baseline.

    Returns (errors, warnings, baseline_mutated).
    """
    errors: list[str] = []
    warnings: list[str] = []
    mutated = False

    ceilings: dict[str, int] = baseline.get("ceilings", DEFAULT_CEILINGS)
    c_abi_headers: set[str] = set(baseline.get("c_abi_headers", DEFAULT_C_ABI_HEADERS))
    files_map: dict[str, dict[str, int]] = baseline.setdefault("files", {})
    rel = metrics.rel_path
    entry: dict[str, int] | None = files_map.get(rel)

    # Q007: Header guard hygiene (checked even on generated files).
    if metrics.is_header:
        if rel in c_abi_headers:
            if not metrics.has_include_guard and not metrics.has_pragma_once:
                errors.append(f"{rel}:1: [Q007] C ABI header must have an #ifndef/#define include guard.")
        elif not metrics.has_pragma_once:
            errors.append(f"{rel}:1: [Q007] Header missing required `#pragma once`.")

    if metrics.is_generated:
        return errors, warnings, mutated

    # Q006: Forbidden platform/rendering includes in libs/*/include/** (never baselined).
    for ln, inc in metrics.forbidden_lib_includes:
        errors.append(
            f"{rel}:{ln}: [Q006] Public library header must not include platform/GPU header `<{inc}>`."
        )

    # Q010: Bare TODO/FIXME/HACK/XXX (never baselined).
    for ln, word in metrics.bare_todo_lines:
        errors.append(
            f"{rel}:{ln}: [Q010] Bare `{word}` forbidden; use `TODO(ISSUE-ID): explanation` format."
        )

    # Q014: Hardcoded car/brand lookup tables forbidden in shared engine modules (never baselined).
    for ln, expr in metrics.forbidden_brand_table_lines:
        errors.append(
            f"{rel}:{ln}: [Q014] Hardcoded car/brand table (`{expr}`) forbidden in shared engine code; "
            f"resolve metadata from IRacingCatalog/VFS."
        )

    # Q015: Shared engine subdirs must stay title-agnostic (never baselined).
    for ln, inc in metrics.forbidden_shared_engine_includes:
        errors.append(
            f"{rel}:{ln}: [Q015] Shared engine module must not include title/DB header `{inc}`; inject an interface."
        )
    for ln, expr in metrics.forbidden_title_branch_lines:
        errors.append(
            f"{rel}:{ln}: [Q015] Shared engine module must not branch on title ID (`{expr}`); use per-title hooks/manifests."
        )

    # Q016: Synthetic FMV fallbacks & self-faking FTUE shortcuts forbidden (never baselined).
    for ln, expr in metrics.forbidden_synthetic_fmv_lines:
        errors.append(
            f"{rel}:{ln}: [Q016] Synthetic FMV fallback or self-faking FTUE shortcut (`{expr}`) forbidden in runtime code."
        )

    # Q020: Slice-overfitting references, fake sleep timers, and synthetic sine-wave audio.
    q020_caps = (guardrails or {}).get("q020_legacy_caps", {})
    q020_cap = int(q020_caps.get(rel, 0))
    if len(metrics.anti_fake_glue_lines) > q020_cap:
        sample = ", ".join(f"L{ln} ({reason})" for ln, reason in metrics.anti_fake_glue_lines[:3])
        if q020_cap > 0:
            errors.append(
                f"{rel}: [Q020] anti-fake-glue hits grew ({q020_cap} -> {len(metrics.anti_fake_glue_lines)}): "
                f"{sample}. Remove slice refs, fake load/save timers, and sine-wave audio instead."
            )
        else:
            errors.append(
                f"{rel}: [Q020] forbidden slice-overfitting, fake sleep timer, or sine-wave audio "
                f"({len(metrics.anti_fake_glue_lines)} hit(s): {sample})."
            )

    ceil_loc = loc_ceiling_for(metrics, ceilings)
    func_limit = ceilings["func_max_loc"]
    lam_limit = ceilings["capture_all_lambda_max_loc"]
    nest_limit = ceilings["max_nesting_depth"]
    inc_limit = ceilings["header_max_includes"]

    # Q001 / Q002: File LOC
    loc_cap = entry["max_loc"] if (entry and "max_loc" in entry) else ceil_loc
    if metrics.loc > loc_cap:
        if entry and "max_loc" in entry:
            delta = metrics.loc - loc_cap
            errors.append(
                f"{rel}: [Q001/Q002] baselined monolith grew by +{delta} LOC ({loc_cap} -> {metrics.loc}). "
                f"Zero growth allowed; extract new logic into a dedicated <{ceil_loc} LOC module."
            )
        else:
            rule = "Q002" if metrics.is_header else "Q001"
            errors.append(
                f"{rel}: [{rule}] {metrics.loc} LOC exceeds hard ceiling ({ceil_loc} LOC). Split into focused files."
            )
    elif not metrics.is_header and entry is None and metrics.loc > SOFT_WARN_LOC:
        warnings.append(
            f"{rel}: [Q001] soft warning: {metrics.loc} LOC (approaching {ceil_loc} LOC ceiling; consider splitting)."
        )

    # Q003: Function length
    fn_cap = entry["max_func_loc"] if (entry and "max_func_loc" in entry) else func_limit
    if metrics.max_func_loc > fn_cap:
        if entry and "max_func_loc" in entry:
            worst = max(metrics.functions, key=lambda f: f.loc)
            errors.append(
                f"{rel}:{worst.start_line}: [Q003] longest function `{worst.name}` grew "
                f"({fn_cap} -> {metrics.max_func_loc} LOC). Zero growth allowed."
            )
        else:
            for fn in metrics.functions:
                if fn.loc > func_limit:
                    errors.append(
                        f"{rel}:{fn.start_line}: [Q003] `{fn.name}` is {fn.loc} LOC (max {func_limit} LOC)."
                    )

    # Q004: Capture-all [&] / [=] lambda length
    lam_cap = entry["max_capture_lambda_loc"] if (entry and "max_capture_lambda_loc" in entry) else lam_limit
    if metrics.max_capture_lambda_loc > lam_cap:
        if entry and "max_capture_lambda_loc" in entry:
            worst = max(metrics.capture_all_lambdas, key=lambda l: l.loc)
            errors.append(
                f"{rel}:{worst.start_line}: [Q004] capture-all [&]/[=] lambda grew "
                f"({lam_cap} -> {metrics.max_capture_lambda_loc} LOC). Zero growth allowed."
            )
        else:
            for lam in metrics.capture_all_lambdas:
                if lam.loc > lam_limit:
                    errors.append(
                        f"{rel}:{lam.start_line}: [Q004] capture-all [&]/[=] lambda is {lam.loc} LOC "
                        f"(max {lam_limit} LOC); extract to a named method/struct."
                    )

    # Q005: Control-flow nesting depth
    nest_cap = entry["max_nesting"] if (entry and "max_nesting" in entry) else nest_limit
    if metrics.max_nesting > nest_cap:
        errors.append(
            f"{rel}:{metrics.max_nesting_line}: [Q005] control-flow nesting depth {metrics.max_nesting} "
            f"exceeds limit ({nest_cap}); flatten with early returns or helpers."
        )

    # Q006: Header #include count & relative ../ includes
    if metrics.is_header:
        inc_cap = entry["max_includes"] if (entry and "max_includes" in entry) else inc_limit
        if metrics.include_count > inc_cap:
            errors.append(
                f"{rel}: [Q006] header has {metrics.include_count} `#include` directives (max {inc_cap})."
            )

    rel_inc_cap = entry["relative_includes"] if (entry and "relative_includes" in entry) else 0
    if len(metrics.relative_includes) > rel_inc_cap:
        ln, inc = metrics.relative_includes[-1]
        errors.append(
            f"{rel}:{ln}: [Q006] relative `../` include `{inc}` forbidden "
            f"(count {len(metrics.relative_includes)} > allowed {rel_inc_cap})."
        )

    # Q008: Raw new / delete
    nd_cap = entry["raw_new_delete"] if (entry and "raw_new_delete" in entry) else 0
    if len(metrics.raw_new_delete_lines) > nd_cap:
        ln, kw = metrics.raw_new_delete_lines[-1]
        errors.append(
            f"{rel}:{ln}: [Q008] raw `{kw}` forbidden; use RAII/smart pointers "
            f"(count {len(metrics.raw_new_delete_lines)} > allowed {nd_cap})."
        )

    # Q009: Uncommented empty catch (...) {}
    ec_cap = entry["empty_catches"] if (entry and "empty_catches" in entry) else 0
    if len(metrics.empty_catch_lines) > ec_cap:
        ln = metrics.empty_catch_lines[-1]
        errors.append(
            f"{rel}:{ln}: [Q009] uncommented empty `catch (...) {{}}` forbidden; handle or document `// reason:`."
        )

    # Q013: Duplicate local utility definitions
    dup_cap = entry["duplicate_helpers"] if (entry and "duplicate_helpers" in entry) else 0
    if len(metrics.duplicate_helper_lines) > dup_cap:
        ln, name = metrics.duplicate_helper_lines[-1]
        errors.append(
            f"{rel}:{ln}: [Q013] duplicate local `{name}` definition; use `shift/core/string_utils.h`."
        )

    # Slack check in CI: prevent banking >= 25 LOC shrink without tightening baseline.
    if check_slack and not errors and entry and "max_loc" in entry:
        shrank = entry["max_loc"] - metrics.loc
        if shrank >= SLACK_LIMIT_LOC:
            errors.append(
                f"{rel}: shrank by {shrank} LOC ({entry['max_loc']} -> {metrics.loc}) without tightening baseline. "
                f"Run `python tools/check-code-quality.py --tighten` and commit `{BASELINE_REL}`."
            )

    # Monotonic shrink-only auto-tightening.
    if auto_tighten and not errors and entry is not None:
        fresh = build_baseline_entry(metrics, ceilings)
        new_entry: dict[str, int] = {}
        for k in BASELINE_NUMERIC_KEYS:
            if k in entry and k in fresh:
                new_entry[k] = min(entry[k], fresh[k])
        if new_entry != entry:
            mutated = True
            if not new_entry:
                del files_map[rel]
            else:
                files_map[rel] = new_entry

    return errors, warnings, mutated


def verify_baseline_monotonic(old_baseline: dict[str, Any], new_baseline: dict[str, Any]) -> list[str]:
    """Ensure new_baseline never relaxes ceilings, never adds baselined files, and never increases limits."""
    errors: list[str] = []

    old_ceil = old_baseline.get("ceilings", {})
    new_ceil = new_baseline.get("ceilings", {})
    for k, old_val in old_ceil.items():
        new_val = new_ceil.get(k)
        if new_val is None or new_val > old_val:
            errors.append(
                f"baseline tamper: ceiling `{k}` increased or removed ({old_val} -> {new_val})."
            )

    old_gen = set(old_baseline.get("generated_files", []))
    new_gen = set(new_baseline.get("generated_files", []))
    for added in sorted(new_gen - old_gen):
        errors.append(f"baseline tamper: unauthorized addition `{added}` to `generated_files`.")

    old_abi = set(old_baseline.get("c_abi_headers", []))
    new_abi = set(new_baseline.get("c_abi_headers", []))
    for added in sorted(new_abi - old_abi):
        errors.append(f"baseline tamper: unauthorized addition `{added}` to `c_abi_headers`.")

    old_files: dict[str, dict[str, int]] = old_baseline.get("files", {})
    new_files: dict[str, dict[str, int]] = new_baseline.get("files", {})

    for rel, new_entry in sorted(new_files.items()):
        if rel not in old_files:
            errors.append(
                f"baseline tamper: new file `{rel}` added to `{BASELINE_REL}` (new files must meet hard ceilings)."
            )
            continue
        old_entry = old_files[rel]
        for k, new_val in sorted(new_entry.items()):
            if k not in old_entry:
                errors.append(
                    f"baseline tamper: `{rel}` added new exemption `{k}={new_val}`."
                )
            elif new_val > old_entry[k]:
                errors.append(
                    f"baseline tamper: `{rel}` raised `{k}` ({old_entry[k]} -> {new_val})."
                )

    return errors


def discover_repo_files(root: Path = ROOT) -> list[Path]:
    found: list[Path] = []
    for sub in SCAN_ROOTS:
        base = root / sub.rstrip("/")
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if p.is_file() and p.suffix.lower() in ALL_EXTS:
                found.append(p)
    return found


def load_baseline(path: Path = BASELINE_PATH) -> dict[str, Any]:
    if not path.is_file():
        return {
            "schema_version": 1,
            "ceilings": dict(DEFAULT_CEILINGS),
            "generated_files": list(DEFAULT_GENERATED_FILES),
            "c_abi_headers": list(DEFAULT_C_ABI_HEADERS),
            "files": {},
        }
    return json.loads(path.read_text(encoding="utf-8"))


def save_baseline(baseline: dict[str, Any], path: Path = BASELINE_PATH) -> None:
    ordered = {
        "schema_version": baseline.get("schema_version", 1),
        "ceilings": baseline.get("ceilings", dict(DEFAULT_CEILINGS)),
        "generated_files": sorted(set(baseline.get("generated_files", DEFAULT_GENERATED_FILES))),
        "c_abi_headers": sorted(set(baseline.get("c_abi_headers", DEFAULT_C_ABI_HEADERS))),
        "files": {k: baseline["files"][k] for k in sorted(baseline.get("files", {}))},
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(ordered, indent=2) + "\n", encoding="utf-8")


def git_show_baseline(git_ref: str) -> dict[str, Any] | None:
    proc = subprocess.run(
        ["git", "show", f"{git_ref}:{BASELINE_REL}"],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    if proc.returncode != 0:
        return None
    return json.loads(proc.stdout)


def load_guardrails(path: Path = GUARDRAILS_PATH) -> dict[str, Any]:
    if not path.is_file():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def save_guardrails(guardrails: dict[str, Any], path: Path = GUARDRAILS_PATH) -> None:
    out = dict(guardrails)
    if "q020_legacy_caps" in out and isinstance(out["q020_legacy_caps"], dict):
        out["q020_legacy_caps"] = {k: out["q020_legacy_caps"][k] for k in sorted(out["q020_legacy_caps"])}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")


def git_show_json(git_ref: str, rel_path: str) -> dict[str, Any] | None:
    proc = subprocess.run(
        ["git", "show", f"{git_ref}:{rel_path}"],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    if proc.returncode != 0:
        return None
    try:
        data = json.loads(proc.stdout)
        return data if isinstance(data, dict) else None
    except json.JSONDecodeError:
        return None


def fh2_scorecard_strict_passed(root: Path = ROOT) -> bool:
    sc_path = root / "parity" / "fh2" / "scorecard.json"
    if not sc_path.is_file():
        return False
    try:
        sc = json.loads(sc_path.read_text(encoding="utf-8"))
    except Exception:
        return False
    verdict = str((sc.get("tiers") or {}).get("verdict") or sc.get("verdict") or "")
    return bool(sc.get("overall_gates_passed")) and verdict == "TIER2_ELIGIBLE"


def verify_guardrails_monotonic(
    old_g: dict[str, Any],
    new_g: dict[str, Any],
    *,
    strict_scorecard_ok: bool = False,
) -> list[str]:
    """Anti-tamper check for config/parity-guardrails.json (shrink-only & floor-preserving)."""
    errors: list[str] = []
    old_floors = old_g.get("strict_parity_floors", {})
    new_floors = new_g.get("strict_parity_floors", {})
    for k in PARITY_GATE_HIGHER_IS_STRICTER:
        if k in old_floors:
            nv = new_floors.get(k)
            if nv is None or float(nv) < float(old_floors[k]):
                errors.append(
                    f"guardrails tamper [Q018]: strict floor `{k}` lowered or removed ({old_floors[k]} -> {nv})."
                )
    for k in PARITY_GATE_LOWER_IS_STRICTER:
        if k in old_floors:
            nv = new_floors.get(k)
            if nv is None or float(nv) > float(old_floors[k]):
                errors.append(
                    f"guardrails tamper [Q018]: strict floor `{k}` relaxed or removed ({old_floors[k]} -> {nv})."
                )

    if old_g.get("freeze_new_fh2_slices_below_tier2") and not strict_scorecard_ok:
        if not new_g.get("freeze_new_fh2_slices_below_tier2"):
            errors.append(
                "guardrails tamper [Q018]: cannot disable `freeze_new_fh2_slices_below_tier2` while FH2 scorecard fails."
            )
        old_max_idx = int(old_g.get("max_frozen_fh2_slice_index", 6))
        new_max_idx = int(new_g.get("max_frozen_fh2_slice_index", old_max_idx))
        if new_max_idx > old_max_idx:
            errors.append(
                f"guardrails tamper [Q018]: `max_frozen_fh2_slice_index` raised ({old_max_idx} -> {new_max_idx}) "
                f"while FH2 scorecard fails."
            )

    old_budgets = old_g.get("title_glue_budgets", {})
    new_budgets = new_g.get("title_glue_budgets", {})
    for sub, old_b in sorted(old_budgets.items()):
        new_b = new_budgets.get(sub)
        if not isinstance(new_b, dict):
            errors.append(f"guardrails tamper [Q019]: removed title glue budget `{sub}`.")
            continue
        for k in ("max_files", "max_loc"):
            if k in old_b and (k not in new_b or int(new_b[k]) > int(old_b[k])):
                errors.append(
                    f"guardrails tamper [Q019]: `{sub}.{k}` increased or removed ({old_b[k]} -> {new_b.get(k)})."
                )
        if old_b.get("forbid_new_files") and not new_b.get("forbid_new_files"):
            errors.append(f"guardrails tamper [Q019]: cannot disable `{sub}.forbid_new_files`.")

    old_caps = old_g.get("q020_legacy_caps", {})
    new_caps = new_g.get("q020_legacy_caps", {})
    for rel, nv in sorted(new_caps.items()):
        if rel not in old_caps:
            errors.append(f"guardrails tamper [Q020]: new file `{rel}` added to `q020_legacy_caps`.")
        elif int(nv) > int(old_caps[rel]):
            errors.append(f"guardrails tamper [Q020]: `{rel}` cap raised ({old_caps[rel]} -> {nv}).")

    return errors


def check_title_glue_budgets(
    guardrails: dict[str, Any],
    *,
    root: Path = ROOT,
    added_paths: list[str] | None = None,
) -> list[str]:
    """Q019: Enforce shrink-only file/LOC caps and new-file freezes on FH2 title-glue dirs."""
    errors: list[str] = []
    budgets = guardrails.get("title_glue_budgets", {})
    if not isinstance(budgets, dict):
        return errors

    for sub, cfg in sorted(budgets.items()):
        if not isinstance(cfg, dict):
            continue
        prefix = sub.rstrip("/") + "/"
        if cfg.get("forbid_new_files") and added_paths:
            for rel in added_paths:
                if rel.startswith(prefix) and is_scannable(rel):
                    errors.append(
                        f"{rel}: [Q019] New file under frozen title-glue dir `{sub}` forbidden; "
                        f"implement in shared core (`libs/` or `apps/carview/{{render,runtime,ui,screens,audio}}/`) "
                        f"or replace existing FH2 glue."
                    )
        dir_path = root / sub
        if not dir_path.is_dir():
            continue
        files = sorted(p for p in dir_path.rglob("*") if p.is_file() and p.suffix.lower() in ALL_EXTS)
        file_count = len(files)
        total_loc = sum(len(p.read_bytes().splitlines()) for p in files)
        max_files = int(cfg.get("max_files", file_count))
        max_loc = int(cfg.get("max_loc", total_loc))
        if file_count > max_files:
            errors.append(
                f"{sub}: [Q019] title-glue file count grew ({max_files} -> {file_count}); "
                f"build in shared core or delete legacy FH2 glue."
            )
        if total_loc > max_loc:
            errors.append(
                f"{sub}: [Q019] title-glue total LOC grew by +{total_loc - max_loc} ({max_loc} -> {total_loc}); "
                f"shrink-only budget enforced by `{GUARDRAILS_REL}`."
            )
    return errors


def check_parity_timelines(
    guardrails: dict[str, Any],
    *,
    root: Path = ROOT,
    only_paths: list[str] | None = None,
    compare_ref: str | None = None,
    strict_scorecard_ok: bool | None = None,
) -> list[str]:
    """Q018: Block Slice 7+ additions while FH2 fails strict Tier 2 and block relaxing .xpad.json gates."""
    errors: list[str] = []
    parity_dir = root / "config" / "parity"
    if only_paths is not None:
        targets = [root / p for p in only_paths if p.startswith("config/parity/") and p.endswith(".xpad.json") and (root / p).is_file()]
    else:
        targets = sorted(parity_dir.rglob("*.xpad.json")) if parity_dir.is_dir() else []

    freeze_active = bool(guardrails.get("freeze_new_fh2_slices_below_tier2", False))
    max_slice_idx = int(guardrails.get("max_frozen_fh2_slice_index", 6))
    sc_ok = fh2_scorecard_strict_passed(root) if strict_scorecard_ok is None else strict_scorecard_ok

    for p in targets:
        rel = p.relative_to(root).as_posix()
        try:
            doc = json.loads(p.read_text(encoding="utf-8"))
        except Exception as exc:
            errors.append(f"{rel}: [Q018] invalid JSON in parity timeline ({exc}).")
            continue
        if not isinstance(doc, dict):
            continue

        game = str(doc.get("game", "")).strip().lower()
        slice_id = str(doc.get("slice_id", p.stem)).strip()
        if freeze_active and not sc_ok and game == "fh2":
            m_idx = PARITY_SLICE_INDEX_RE.match(slice_id) or PARITY_SLICE_INDEX_RE.match(p.name)
            if m_idx and int(m_idx.group(1)) > max_slice_idx:
                errors.append(
                    f"{rel}: [Q018] FH2 Slice {m_idx.group(1)} (`{slice_id}`) is frozen until Phases 0-5 pass "
                    f"strict 1:1 parity gates (`parity/fh2/scorecard.json` `TIER2_ELIGIBLE`)."
                )

        if compare_ref:
            old_doc = git_show_json(compare_ref, rel)
            if isinstance(old_doc, dict):
                old_g = old_doc.get("gates") or {}
                new_g = doc.get("gates") or {}
                for k in PARITY_GATE_HIGHER_IS_STRICTER:
                    if k in old_g:
                        nv = new_g.get(k)
                        if nv is None or float(nv) < float(old_g[k]):
                            errors.append(
                                f"{rel}: [Q018] parity gate `{k}` was lowered ({old_g[k]} -> {nv}); gates are ratchet-only."
                            )
                for k in PARITY_GATE_LOWER_IS_STRICTER:
                    if k in old_g:
                        nv = new_g.get(k)
                        if nv is None or float(nv) > float(old_g[k]):
                            errors.append(
                                f"{rel}: [Q018] parity gate `{k}` was relaxed ({old_g[k]} -> {nv}); gates are ratchet-only."
                            )
    return errors


def get_staged_files() -> list[str]:
    proc = subprocess.run(
        ["git", "diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"],
        cwd=ROOT,
        capture_output=True,
        check=True,
    )
    return [p for p in proc.stdout.decode("utf-8", errors="replace").split("\0") if p]


def cmd_init_baseline() -> int:
    generated_files = set(DEFAULT_GENERATED_FILES)
    baseline: dict[str, Any] = {
        "schema_version": 1,
        "ceilings": dict(DEFAULT_CEILINGS),
        "generated_files": list(DEFAULT_GENERATED_FILES),
        "c_abi_headers": list(DEFAULT_C_ABI_HEADERS),
        "files": {},
    }
    scanned = 0
    for path in discover_repo_files():
        rel = path.relative_to(ROOT).as_posix()
        metrics = analyze_source(rel, path.read_bytes(), generated_files)
        scanned += 1
        entry = build_baseline_entry(metrics, DEFAULT_CEILINGS)
        if entry:
            baseline["files"][rel] = entry

    save_baseline(baseline)
    print(
        f"code-quality: initialized {BASELINE_REL} ({scanned} files scanned, "
        f"{len(baseline['files'])} files baselined)."
    )
    return 0


def cmd_tighten() -> int:
    baseline = load_baseline()
    generated_files = set(baseline.get("generated_files", DEFAULT_GENERATED_FILES))
    ceilings = baseline.get("ceilings", DEFAULT_CEILINGS)
    files_map: dict[str, dict[str, int]] = baseline.setdefault("files", {})

    tightened = 0
    graduated = 0
    removed_missing = 0

    for rel in list(files_map.keys()):
        p = ROOT / rel
        if not p.is_file():
            del files_map[rel]
            removed_missing += 1
            continue
        old_entry = files_map[rel]
        metrics = analyze_source(rel, p.read_bytes(), generated_files)
        fresh = build_baseline_entry(metrics, ceilings)
        new_entry: dict[str, int] = {}
        for k in BASELINE_NUMERIC_KEYS:
            if k in old_entry and k in fresh:
                new_entry[k] = min(old_entry[k], fresh[k])
        if not new_entry:
            del files_map[rel]
            graduated += 1
        elif new_entry != old_entry:
            files_map[rel] = new_entry
            tightened += 1

    if tightened or graduated or removed_missing:
        save_baseline(baseline)

    # Also tighten config/parity-guardrails.json downward (Q019 budgets & Q020 legacy caps).
    guardrails = load_guardrails()
    g_mutated = False
    if guardrails:
        for sub, cfg in (guardrails.get("title_glue_budgets") or {}).items():
            dir_path = ROOT / sub
            if not isinstance(cfg, dict) or not dir_path.is_dir():
                continue
            files = sorted(p for p in dir_path.rglob("*") if p.is_file() and p.suffix.lower() in ALL_EXTS)
            fc = len(files)
            loc = sum(len(p.read_bytes().splitlines()) for p in files)
            if fc < int(cfg.get("max_files", fc)):
                cfg["max_files"] = fc
                g_mutated = True
            if loc < int(cfg.get("max_loc", loc)):
                cfg["max_loc"] = loc
                g_mutated = True
        q020_caps = guardrails.get("q020_legacy_caps") or {}
        for rel in list(q020_caps.keys()):
            p = ROOT / rel
            if not p.is_file():
                del q020_caps[rel]
                g_mutated = True
                continue
            m = analyze_source(rel, p.read_bytes(), generated_files)
            hits = len(m.anti_fake_glue_lines)
            if hits == 0:
                del q020_caps[rel]
                g_mutated = True
            elif hits < int(q020_caps[rel]):
                q020_caps[rel] = hits
                g_mutated = True
        if g_mutated:
            save_guardrails(guardrails)

    print(
        f"code-quality: tighten complete (tightened={tightened}, graduated={graduated}, "
        f"removed_missing={removed_missing}, remaining={len(files_map)}, guardrails_tightened={g_mutated})."
    )
    return 0


def cmd_check_files(
    paths: list[str],
    *,
    auto_tighten: bool = False,
    stage_baseline: bool = False,
    check_slack: bool = False,
    exit_code_on_error: int = 1,
) -> int:
    baseline = load_baseline()
    guardrails = load_guardrails()
    generated_files = set(baseline.get("generated_files", DEFAULT_GENERATED_FILES))

    all_errors: list[str] = []
    all_warnings: list[str] = []
    any_mutated = False
    checked = 0
    touched_rels: list[str] = []

    for raw_p in paths:
        p = Path(raw_p)
        if not p.is_absolute():
            p = (ROOT / p).resolve()
        rel = normalize_rel(p)
        if rel is None or not p.is_file():
            continue
        touched_rels.append(rel)
        if not is_scannable(rel):
            continue
        metrics = analyze_source(rel, p.read_bytes(), generated_files)
        errs, warns, mutated = check_file_metrics(
            metrics,
            baseline,
            guardrails=guardrails,
            auto_tighten=auto_tighten,
            check_slack=check_slack,
        )
        all_errors.extend(errs)
        all_warnings.extend(warns)
        any_mutated = any_mutated or mutated
        checked += 1

    # Q018/Q019 checks when editing parity timelines or frozen title-glue directories.
    if touched_rels and guardrails:
        parity_touched = [r for r in touched_rels if r.startswith("config/parity/") and r.endswith(".xpad.json")]
        if parity_touched:
            all_errors.extend(check_parity_timelines(guardrails, only_paths=parity_touched, compare_ref="HEAD"))
        budgets = guardrails.get("title_glue_budgets") or {}
        if any(any(r.startswith(sub.rstrip("/") + "/") for sub in budgets) for r in touched_rels):
            untracked = get_added_files(["ls-files", "--others", "--exclude-standard"])
            staged_added = get_added_files(["diff", "--cached", "--name-only", "--diff-filter=A"])
            all_errors.extend(check_title_glue_budgets(guardrails, added_paths=sorted(set(untracked + staged_added))))

    for w in all_warnings:
        print(f"WARN: {w}", file=sys.stderr)
    for e in all_errors:
        print(f"ERROR: {e}", file=sys.stderr)

    if all_errors:
        print(f"code-quality: {len(all_errors)} violation(s) across {checked} file(s).", file=sys.stderr)
        return exit_code_on_error

    if any_mutated and auto_tighten:
        save_baseline(baseline)
        if stage_baseline:
            subprocess.run(["git", "add", BASELINE_REL], cwd=ROOT, check=False)
        print(f"code-quality: auto-tightened {BASELINE_REL}.")

    return 0


def cmd_hook_stdin() -> int:
    raw = sys.stdin.read()
    if not raw.strip():
        return 0
    try:
        payload = json.loads(raw)
    except json.JSONDecodeError:
        return 0

    tool_input = payload.get("tool_input") if isinstance(payload, dict) else None
    if not isinstance(tool_input, dict):
        return 0

    candidates: list[str] = []
    for key in ("file_path", "path"):
        val = tool_input.get(key)
        if isinstance(val, str) and val:
            candidates.append(val)
    files_list = tool_input.get("files")
    if isinstance(files_list, list):
        for item in files_list:
            if isinstance(item, str) and item:
                candidates.append(item)

    if not candidates:
        return 0

    return cmd_check_files(candidates, auto_tighten=False, exit_code_on_error=2)


def check_ftue_script_content(rel_path: str, text: str) -> list[str]:
    errs: list[str] = []
    for line_no, raw_line in enumerate(text.splitlines(), 1):
        code_part = raw_line.split("#", 1)[0]
        m = FORBIDDEN_FTUE_SCRIPT_VERB_RE.match(code_part)
        if m:
            errs.append(
                f"{rel_path}:{line_no}: [Q016] Self-faking FTUE directive `{m.group(1)}` forbidden; "
                f"drive or press real XInput inputs instead."
            )
    return errs


def check_ftue_scripts(root: Path = ROOT, only_paths: list[str] | None = None) -> list[str]:
    errs: list[str] = []
    if only_paths is not None:
        targets = [root / p for p in only_paths if p.endswith(".shftue") and (root / p).is_file()]
    else:
        ftue_dir = root / "config" / "ftue"
        targets = sorted(ftue_dir.rglob("*.shftue")) if ftue_dir.is_dir() else []
    for p in targets:
        rel = p.relative_to(root).as_posix()
        errs.extend(check_ftue_script_content(rel, p.read_text(encoding="utf-8", errors="replace")))
    return errs


def is_flat_carview_file(rel_path: str) -> bool:
    if not rel_path.startswith("apps/carview/") or not is_scannable(rel_path):
        return False
    return "/" not in rel_path[len("apps/carview/") :]


def check_new_flat_carview_files(added_paths: list[str]) -> list[str]:
    errs: list[str] = []
    for rel in added_paths:
        if is_flat_carview_file(rel):
            errs.append(
                f"{rel}: [Q017] New flat file in `apps/carview/` forbidden; place under "
                f"`apps/carview/{{render,audio,fmv,ui,screens,runtime,titles}}/`."
            )
    return errs


def get_added_files(git_args: list[str]) -> list[str]:
    res = subprocess.run(
        ["git", *git_args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        return []
    return [line.strip().replace("\\", "/") for line in res.stdout.splitlines() if line.strip()]


def cmd_staged(auto_tighten: bool) -> int:
    staged = get_staged_files()
    guardrails = load_guardrails()

    # Anti-tamper check if baseline itself is staged and HEAD already has one.
    if BASELINE_REL in staged:
        old_b = git_show_baseline("HEAD")
        if old_b is not None:
            new_b = load_baseline()
            tamper_errs = verify_baseline_monotonic(old_b, new_b)
            if tamper_errs:
                for e in tamper_errs:
                    print(f"ERROR: {e}", file=sys.stderr)
                return 1

    if GUARDRAILS_REL in staged:
        old_g = git_show_json("HEAD", GUARDRAILS_REL)
        if old_g is not None:
            g_tamper = verify_guardrails_monotonic(
                old_g, guardrails, strict_scorecard_ok=fh2_scorecard_strict_passed()
            )
            if g_tamper:
                for e in g_tamper:
                    print(f"ERROR: {e}", file=sys.stderr)
                return 1

    added_staged = get_added_files(["diff", "--cached", "--name-only", "--diff-filter=A"])
    flat_errs = check_new_flat_carview_files(added_staged)
    ftue_errs = check_ftue_scripts(only_paths=staged)
    parity_errs = check_parity_timelines(guardrails, only_paths=staged, compare_ref="HEAD") if guardrails else []
    glue_errs = check_title_glue_budgets(guardrails, added_paths=added_staged) if guardrails else []
    if flat_errs or ftue_errs or parity_errs or glue_errs:
        for e in [*flat_errs, *ftue_errs, *parity_errs, *glue_errs]:
            print(f"ERROR: {e}", file=sys.stderr)
        return 1

    cpp_staged = [p for p in staged if is_scannable(p)]
    if not cpp_staged:
        return 0
    return cmd_check_files(
        cpp_staged,
        auto_tighten=auto_tighten,
        stage_baseline=auto_tighten,
        check_slack=False,
    )


def cmd_ci(verify_ref: str | None) -> int:
    baseline = load_baseline()
    guardrails = load_guardrails()
    errors: list[str] = []
    added_since_ref: list[str] = []

    if verify_ref:
        old_b = git_show_baseline(verify_ref)
        if old_b is None:
            print(f"code-quality: note: {BASELINE_REL} not found at {verify_ref}; skipping baseline diff.")
        else:
            errors.extend(verify_baseline_monotonic(old_b, baseline))
        old_g = git_show_json(verify_ref, GUARDRAILS_REL)
        if old_g is not None:
            errors.extend(
                verify_guardrails_monotonic(
                    old_g, guardrails, strict_scorecard_ok=fh2_scorecard_strict_passed()
                )
            )
        added_since_ref = get_added_files(["diff", "--name-only", "--diff-filter=A", verify_ref])
        errors.extend(
            check_new_flat_carview_files([p for p in added_since_ref if p.startswith("apps/carview/")])
        )

    generated_files = set(baseline.get("generated_files", DEFAULT_GENERATED_FILES))
    repo_files = discover_repo_files()
    warnings: list[str] = []

    for p in repo_files:
        rel = p.relative_to(ROOT).as_posix()
        metrics = analyze_source(rel, p.read_bytes(), generated_files)
        errs, warns, _ = check_file_metrics(
            metrics,
            baseline,
            guardrails=guardrails,
            auto_tighten=False,
            check_slack=True,
        )
        errors.extend(errs)
        warnings.extend(warns)

    errors.extend(check_ftue_scripts())
    if guardrails:
        errors.extend(check_parity_timelines(guardrails, compare_ref=verify_ref))
        errors.extend(check_title_glue_budgets(guardrails, added_paths=added_since_ref))

    for e in errors:
        print(f"ERROR: {e}", file=sys.stderr)

    if errors:
        print(f"code-quality: FAILED with {len(errors)} error(s) across {len(repo_files)} file(s).", file=sys.stderr)
        return 1

    print(
        f"code-quality: OK ({len(repo_files)} files checked, {len(baseline.get('files', {}))} baselined, "
        f"{len(warnings)} soft warnings)."
    )
    return 0


def cmd_self_test() -> int:
    failures: list[str] = []

    def assert_eq(name: str, got: Any, expected: Any) -> None:
        if got != expected:
            failures.append(f"{name}: expected {expected!r}, got {got!r}")

    def assert_true(name: str, cond: bool, msg: str = "") -> None:
        if not cond:
            failures.append(f"{name}: assertion failed {msg}")

    # 1. Lexer: raw strings, comments, digit separators must not create fake braces/new/TODO.
    sample_lex = (
        b'#pragma once\n'
        b'#include <string>\n'
        b'int foo() {\n'
        b'  int million = 1\'000\'000;\n'
        b'  const char* s = R"RAW( } } } new Foo(); if (a) { { { { { { // TODO )RAW";\n'
        b'  /* multi-line comment\n'
        b'     } } new Bar(); // FIXME\n'
        b'  */\n'
        b'  // TODO(#42): valid tagged todo\n'
        b'  return million;\n'
        b'}\n'
    )
    m1 = analyze_source("libs/core/include/test_lex.h", sample_lex, set())
    assert_eq("lex.loc", m1.loc, 11)
    assert_eq("lex.funcs", len(m1.functions), 1)
    assert_eq("lex.func_name", m1.functions[0].name, "foo")
    assert_eq("lex.func_loc", m1.functions[0].loc, 9)
    assert_eq("lex.nesting", m1.max_nesting, 0)
    assert_eq("lex.raw_new_delete", len(m1.raw_new_delete_lines), 0)
    assert_eq("lex.bare_todo", len(m1.bare_todo_lines), 1)  # FIXME inside /* */ comment!
    assert_eq("lex.pragma_once", m1.has_pragma_once, True)

    # 2. Capture-all lambda detection ([&], [=], [&, x]) vs explicit ([&x], []).
    lam_lines = ["void driver() {\n"]
    lam_lines.append("  auto big = [&](int x) {\n")
    lam_lines.extend(["    x += 1;\n"] * 32)
    lam_lines.append("  };\n")
    lam_lines.append("  auto explicit_cap = [&x](int y) {\n")
    lam_lines.extend(["    y += 1;\n"] * 35)
    lam_lines.append("  };\n")
    lam_lines.append("}\n")
    m2 = analyze_source("apps/carview/sample_lam.cpp", "".join(lam_lines).encode(), set())
    assert_eq("lambda.cap_all_count", len(m2.capture_all_lambdas), 1)
    assert_eq("lambda.cap_all_loc", m2.max_capture_lambda_loc, 34)

    # 3. Control-flow nesting depth (6 levels triggers Q005; else-if does not inflate depth).
    nest_code = (
        b"void deep(int n) {\n"
        b"  if (n > 0) {\n"
        b"    for (int i = 0; i < n; ++i) {\n"
        b"      while (i > 0) {\n"
        b"        switch (i) {\n"
        b"          default: {\n"
        b"            if (i == 1) {\n"
        b"              try {\n"
        b"                break;\n"
        b"              } catch (...) {}\n"
        b"            } else if (i == 2) {\n"
        b"              break;\n"
        b"            }\n"
        b"          }\n"
        b"        }\n"
        b"      }\n"
        b"    }\n"
        b"  }\n"
        b"}\n"
    )
    m3 = analyze_source("apps/carview/deep.cpp", nest_code, set())
    assert_eq("nest.depth", m3.max_nesting, 6)
    assert_eq("nest.empty_catch", len(m3.empty_catch_lines), 1)

    # 4. Commented empty catch is allowed; placement new and `= delete` are allowed.
    ok_code = (
        b"struct A {\n"
        b"  A(const A&) = delete;\n"
        b"  void f(void* p) {\n"
        b"    new (p) int(42);\n"
        b"    try { } catch (...) { /* reason: best-effort cleanup */ }\n"
        b"  }\n"
        b"};\n"
    )
    m4 = analyze_source("apps/carview/ok.cpp", ok_code, set())
    assert_eq("ok.raw_new_delete", len(m4.raw_new_delete_lines), 0)
    assert_eq("ok.empty_catch", len(m4.empty_catch_lines), 0)

    # 5. Raw new/delete, duplicate helper, forbidden public lib include, missing pragma once, bare TODO.
    bad_hdr = (
        b'#include <SDL3/SDL.h>\n'
        b'#include "../foo.h"\n'
        b'// TODO fix this\n'
        b'inline std::string lower_ascii(std::string_view s) { auto* p = new int(1); delete p; return ""; }\n'
    )
    m5 = analyze_source("libs/drive/include/drive/bad.h", bad_hdr, set())
    errs5, _, _ = check_file_metrics(m5, {"ceilings": DEFAULT_CEILINGS, "files": {}})
    joined5 = "\n".join(errs5)
    for code in ("Q006", "Q007", "Q008", "Q010", "Q013"):
        assert_true(f"bad_hdr.{code}", code in joined5, f"missing {code} in:\n{joined5}")

    # 6. Monotonic shrink-only tightening & graduation.
    base = {
        "schema_version": 1,
        "ceilings": dict(DEFAULT_CEILINGS),
        "generated_files": [],
        "c_abi_headers": [],
        "files": {
            "apps/carview/big.cpp": {"max_loc": 900, "max_func_loc": 150, "max_nesting": 7},
        },
    }
    # +1 line must fail immediately
    grown = FileMetrics(rel_path="apps/carview/big.cpp", is_header=False, is_test=False, is_generated=False, loc=901)
    errs_grow, _, _ = check_file_metrics(grown, base, auto_tighten=True)
    assert_true("ratchet.grow_fails", len(errs_grow) == 1 and "+1 LOC" in errs_grow[0], str(errs_grow))

    # Shrinking to 820 LOC tightens max_loc to 820 and drops max_func_loc & max_nesting!
    shrunk = FileMetrics(rel_path="apps/carview/big.cpp", is_header=False, is_test=False, is_generated=False, loc=820)
    errs_shrink, _, mutated = check_file_metrics(shrunk, base, auto_tighten=True)
    assert_eq("ratchet.shrink_ok", errs_shrink, [])
    assert_eq("ratchet.shrink_mutated", mutated, True)
    assert_eq("ratchet.shrink_entry", base["files"]["apps/carview/big.cpp"], {"max_loc": 820})

    # Shrinking below 750 graduates the file completely off the baseline!
    grad = FileMetrics(rel_path="apps/carview/big.cpp", is_header=False, is_test=False, is_generated=False, loc=700)
    errs_grad, _, mutated_g = check_file_metrics(grad, base, auto_tighten=True)
    assert_eq("ratchet.grad_ok", errs_grad, [])
    assert_eq("ratchet.grad_mutated", mutated_g, True)
    assert_true("ratchet.grad_removed", "apps/carview/big.cpp" not in base["files"])

    # 7. Anti-tamper rejection: raising limit, adding file, raising ceiling.
    old_b = {
        "schema_version": 1,
        "ceilings": dict(DEFAULT_CEILINGS),
        "generated_files": ["a.h"],
        "c_abi_headers": ["b.h"],
        "files": {"apps/a.cpp": {"max_loc": 900}},
    }
    tampered_b = {
        "schema_version": 1,
        "ceilings": {**DEFAULT_CEILINGS, "cpp_max_loc": 800},
        "generated_files": ["a.h", "evil.h"],
        "c_abi_headers": ["b.h"],
        "files": {"apps/a.cpp": {"max_loc": 901}, "apps/new_monolith.cpp": {"max_loc": 1000}},
    }
    tamper_errs = verify_baseline_monotonic(old_b, tampered_b)
    assert_eq("tamper.count", len(tamper_errs), 4)

    # 8. Valid tightening passes verify_baseline_monotonic.
    tighter_b = {
        "schema_version": 1,
        "ceilings": dict(DEFAULT_CEILINGS),
        "generated_files": ["a.h"],
        "c_abi_headers": ["b.h"],
        "files": {"apps/a.cpp": {"max_loc": 850}},
    }
    assert_eq("tamper.valid_tighten", verify_baseline_monotonic(old_b, tighter_b), [])

    # 9. Q013 renamed helper clones, Q015 shared-engine boundary, Q017 flat carview rejection.
    shared_bad = (
        b'#include "fh1data/archive.h"\n'
        b'#include <sqlite3.h>\n'
        b'#include "titles/fh1/fh1_audio_sources.h"\n'
        b'std::string to_lower_ascii(std::string_view s) { return std::string(s); }\n'
        b'bool check_title(std::string_view id) { return id == "fh2" || is_fm4(); }\n'
    )
    m9 = analyze_source("apps/carview/runtime/bad_shared.cpp", shared_bad, set())
    errs9, _, _ = check_file_metrics(m9, {"ceilings": DEFAULT_CEILINGS, "files": {}})
    joined9 = "\n".join(errs9)
    assert_true("shared.Q013", "Q013" in joined9, joined9)
    assert_true("shared.Q015_inc", "fh1data/archive.h" in joined9 and "sqlite3.h" in joined9, joined9)
    assert_true("shared.Q015_title_inc", "titles/fh1/fh1_audio_sources.h" in joined9, joined9)
    assert_true("shared.Q015_branch", '== "fh2"' in joined9, joined9)
    shared_bad_helper = b"bool f() { return is_fm4(); }\n"
    m9b = analyze_source("apps/carview/screens/bad_helper.cpp", shared_bad_helper, set())
    errs9b, _, _ = check_file_metrics(m9b, {"ceilings": DEFAULT_CEILINGS, "files": {}})
    assert_true("shared.Q015_helper", any("is_fm4(" in e for e in errs9b), "\n".join(errs9b))
    q017_errs = check_new_flat_carview_files(["apps/carview/new_monolith.cpp", "apps/carview/runtime/ok.cpp"])
    assert_eq("shared.Q017_count", len(q017_errs), 1)
    assert_true("shared.Q017_code", "Q017" in q017_errs[0], q017_errs[0])

    # 10. Q014 hardcoded car/brand tables & Q016 synthetic FMV / self-faking FTUE verbs.
    q014_bad = (
        b'static const char* kMarqueRules[] = {"Ferrari", "Lamborghini", "Porsche"};\n'
    )
    m10 = analyze_source("apps/carview/audio/bad_brands.cpp", q014_bad, set())
    errs10, _, _ = check_file_metrics(m10, {"ceilings": DEFAULT_CEILINGS, "files": {}})
    joined10 = "\n".join(errs10)
    assert_true("shared.Q014", "Q014" in joined10, joined10)

    q016_bad = (
        b'void play_fallback() {\n'
        b'  render_cinema_presentation_frame();\n'
        b'  open_synthetic(320, 180, 30.0, 2.0, "Fake");\n'
        b'  auto k = FtueStepKind::kJumpStage;\n'
        b'}\n'
    )
    m11 = analyze_source("apps/carview/fmv/bad_fmv.cpp", q016_bad, set())
    errs11, _, _ = check_file_metrics(m11, {"ceilings": DEFAULT_CEILINGS, "files": {}})
    joined11 = "\n".join(errs11)
    assert_true("shared.Q016_cpp", joined11.count("[Q016]") == 3, joined11)

    ftue_bad = check_ftue_script_content(
        "config/ftue/bad.shftue",
        "# comment jump_stage ignored\njump_stage HuracanArrivalDrive\ntrigger_event bonus_board\npress A hold=0.1\n",
    )
    assert_eq("shared.Q016_ftue_count", len(ftue_bad), 2)
    assert_true("shared.Q016_ftue_code", all("[Q016]" in e for e in ftue_bad), str(ftue_bad))

    # 11. Q018 (Slice 7+ freeze & floor anti-tamper), Q019 (FH2 title-glue freeze/budget), Q020 (anti-fake-glue).
    sample_g = {
        "strict_parity_floors": {
            "min_mean_ms_ssim": 0.75,
            "max_mean_delta_e00": 10.0,
            "max_lufs_delta_db": 3.0,
            "min_audio_envelope_corr": 0.70,
            "max_audio_octave_delta_db": 6.0,
        },
        "freeze_new_fh2_slices_below_tier2": True,
        "max_frozen_fh2_slice_index": 6,
        "title_glue_budgets": {
            "apps/carview/titles/fh2": {"max_files": 2, "max_loc": 20, "forbid_new_files": True},
        },
        "q020_legacy_caps": {"games/fh2/src/fh2_audio_stingers.cpp": 1},
    }
    bad_g = {
        "strict_parity_floors": {"min_mean_ms_ssim": 0.50, "max_mean_delta_e00": 18.0},
        "freeze_new_fh2_slices_below_tier2": False,
        "max_frozen_fh2_slice_index": 8,
        "title_glue_budgets": {
            "apps/carview/titles/fh2": {"max_files": 3, "max_loc": 25, "forbid_new_files": False},
        },
        "q020_legacy_caps": {"games/fh2/src/fh2_audio_stingers.cpp": 2, "apps/carview/titles/fh2/new.cpp": 1},
    }
    gt_errs = verify_guardrails_monotonic(sample_g, bad_g, strict_scorecard_ok=False)
    assert_true("guardrails.Q018_floor", any("[Q018]" in e for e in gt_errs), str(gt_errs))
    assert_true("guardrails.Q019_budget", any("[Q019]" in e for e in gt_errs), str(gt_errs))
    assert_true("guardrails.Q020_cap", any("[Q020]" in e for e in gt_errs), str(gt_errs))

    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        (tmp / "config" / "parity").mkdir(parents=True)
        (tmp / "config" / "parity" / "slice7_showcases.xpad.json").write_text(
            json.dumps({"game": "fh2", "slice_id": "slice7_showcases", "gates": {"min_mean_ms_ssim": 0.40}}),
            encoding="utf-8",
        )
        q018_errs = check_parity_timelines(sample_g, root=tmp, strict_scorecard_ok=False)
        assert_true("guardrails.Q018_slice7_blocked", any("[Q018]" in e for e in q018_errs), str(q018_errs))

        fh2_dir = tmp / "apps" / "carview" / "titles" / "fh2"
        fh2_dir.mkdir(parents=True)
        (fh2_dir / "a.cpp").write_text("int a() { return 1; }\n" * 15, encoding="utf-8")
        (fh2_dir / "b.cpp").write_text("int b() { return 2; }\n" * 10, encoding="utf-8")
        q019_errs = check_title_glue_budgets(
            sample_g, root=tmp, added_paths=["apps/carview/titles/fh2/c.cpp"]
        )
        assert_true("guardrails.Q019_new_file", any("New file under frozen" in e for e in q019_errs), str(q019_errs))
        assert_true("guardrails.Q019_loc_cap", any("total LOC grew" in e for e in q019_errs), str(q019_errs))

    q020_bad = (
        b"// synced to slice5_garage_upgrades_swap.xpad.json\n"
        b"constexpr double kSwapLoadSec = 6.2;\n"
        b"double synth(double phase1) { return std::sin(phase1); }\n"
    )
    m12 = analyze_source("games/fh2/src/new_audio_hack.cpp", q020_bad, set())
    errs12, _, _ = check_file_metrics(m12, {"ceilings": DEFAULT_CEILINGS, "files": {}}, guardrails=sample_g)
    assert_true("guardrails.Q020_new_file", any("[Q020]" in e for e in errs12), str(errs12))
    assert_eq("guardrails.Q020_hit_count", len(m12.anti_fake_glue_lines), 3)

    if failures:
        for f in failures:
            print(f"FAIL: {f}", file=sys.stderr)
        print(f"code-quality self-test: {len(failures)} failure(s).", file=sys.stderr)
        return 1

    print("code-quality self-test: all checks passed.")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Shift Engine C++20 code quality & anti-monolith gate.")
    parser.add_argument("--init-baseline", action="store_true", help="Generate config/code-quality-baseline.json.")
    parser.add_argument("--tighten", action="store_true", help="Shrink baseline ceilings downward where files shrank.")
    parser.add_argument("--auto-tighten", action="store_true", help="Tighten baseline automatically on passing check.")
    parser.add_argument("--files", nargs="+", help="Check specific file paths.")
    parser.add_argument("--staged", action="store_true", help="Check git-staged C++ files.")
    parser.add_argument("--hook-stdin", action="store_true", help="Read PostToolUse JSON from stdin.")
    parser.add_argument("--ci", action="store_true", help="Run full-repository CI quality audit.")
    parser.add_argument("--verify-baseline", metavar="GIT_REF", help="Verify baseline never grew vs GIT_REF.")
    parser.add_argument("--self-test", action="store_true", help="Run internal synthetic self-tests.")
    args = parser.parse_args(argv)

    if args.self_test:
        return cmd_self_test()
    if args.init_baseline:
        return cmd_init_baseline()
    if args.tighten:
        return cmd_tighten()
    if args.hook_stdin:
        return cmd_hook_stdin()
    if args.staged:
        return cmd_staged(auto_tighten=args.auto_tighten)
    if args.files:
        return cmd_check_files(args.files, auto_tighten=args.auto_tighten)
    if args.ci:
        return cmd_ci(verify_ref=args.verify_baseline)
    if args.verify_baseline:
        old_b = git_show_baseline(args.verify_baseline)
        if old_b is None:
            print(f"code-quality: note: {BASELINE_REL} not found at {args.verify_baseline}.")
            return 0
        errs = verify_baseline_monotonic(old_b, load_baseline())
        for e in errs:
            print(f"ERROR: {e}", file=sys.stderr)
        return 1 if errs else 0

    parser.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
