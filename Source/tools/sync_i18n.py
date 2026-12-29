#!/usr/bin/env python3
"""
Compare i18n Extraction, Sync & Static Leak-Proof Guard (v9.0.0)

Usage:
  python Source/tools/sync_i18n.py --extract [--out-json <file>]
  python Source/tools/sync_i18n.py --sync [--apply-dict <dict.json>] [--prune]
  python Source/tools/sync_i18n.py --dump-missing <missing.json>
  python Source/tools/sync_i18n.py --check
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Dict, List, Set, Tuple

CJK_RE = re.compile(r"[\u4e00-\u9fff]")
PLACEHOLDER_RE = re.compile(r"%([1-9][0-9]?)")

# Files / exact literals intentionally exempt from i18n::tr() wrapping:
# - appversion.h: compile-time author macro
# - compare_com_main.cpp: pure Win32 zero-Qt console stub (handles its own bilingual fallback)
# - helpcontent.cpp: replaced by standalone bilingual HTML in Batch 5
# - apptheme_dialogs.cpp: Qt built-in standard button/menu Chinese fallback (guarded by !i18n::isEnglish())
ALLOWLIST_FILES = {
    "src/core/appversion.h",
    "compare_app/compare_com_main.cpp",
    "ui/shell/helpcontent.cpp",
    "ui/kit/apptheme_dialogs.cpp",
}

ALLOWLIST_EXACT_LITERALS = {
    "简体中文",
}

AUTONYM_TRANSLATIONS_ALLOW_CJK = {
    "简体中文",
}

WRAPPER_RE = re.compile(r"(?:i18n::tr|i18n::trStd|i18n::trNoop)\s*\(\s*$")


def unescape_cpp_string(raw: str) -> str:
    """Decode standard C++ string literal escapes into the runtime UTF-8 string."""
    out: List[str] = []
    i = 0
    n = len(raw)
    while i < n:
        ch = raw[i]
        if ch != "\\":
            out.append(ch)
            i += 1
            continue
        if i + 1 >= n:
            out.append("\\")
            break
        nxt = raw[i + 1]
        simple = {
            "n": "\n",
            "r": "\r",
            "t": "\t",
            "\\": "\\",
            '"': '"',
            "'": "'",
            "0": "\0",
            "a": "\a",
            "b": "\b",
            "f": "\f",
            "v": "\v",
            "?": "?",
        }
        if nxt in simple:
            out.append(simple[nxt])
            i += 2
        elif nxt == "u" and i + 6 <= n:
            try:
                out.append(chr(int(raw[i + 2 : i + 6], 16)))
                i += 6
            except ValueError:
                out.append(ch)
                i += 1
        elif nxt == "U" and i + 10 <= n:
            try:
                out.append(chr(int(raw[i + 2 : i + 10], 16)))
                i += 10
            except ValueError:
                out.append(ch)
                i += 1
        elif nxt == "x":
            j = i + 2
            while j < n and raw[j] in "0123456789abcdefABCDEF":
                j += 1
            if j > i + 2:
                out.append(chr(int(raw[i + 2 : j], 16)))
                i = j
            else:
                out.append(ch)
                i += 1
        else:
            out.append(nxt)
            i += 2
    return "".join(out)


def scan_cpp_strings(code: str) -> List[Tuple[str, int, str, bool]]:
    """
    Scan a C++ file for string literals (skipping comments and char literals).
    Returns list of (prefix_before_string, line_no, decoded_value, is_raw).
    """
    results: List[Tuple[str, int, str, bool]] = []
    i = 0
    n = len(code)
    line = 1

    while i < n:
        c = code[i]
        if c == "\n":
            line += 1
            i += 1
        elif c == "/" and i + 1 < n and code[i + 1] == "/":
            nl = code.find("\n", i + 2)
            if nl == -1:
                break
            line += 1
            i = nl + 1
        elif c == "/" and i + 1 < n and code[i + 1] == "*":
            end = code.find("*/", i + 2)
            if end == -1:
                break
            line += code.count("\n", i, end + 2)
            i = end + 2
        elif c == "R" and i + 1 < n and code[i + 1] == '"':
            paren = code.find("(", i + 2)
            if paren != -1:
                delim = code[i + 2 : paren]
                if "\n" not in delim and len(delim) <= 16:
                    end_tok = ")" + delim + '"'
                    end = code.find(end_tok, paren + 1)
                    if end != -1:
                        pfx = code[max(0, i - 40) : i]
                        val = code[paren + 1 : end]
                        results.append((pfx, line, val, True))
                        line += code.count("\n", i, end + len(end_tok))
                        i = end + len(end_tok)
                        continue
            i += 1
        elif c == '"':
            start_line = line
            pfx = code[max(0, i - 40) : i]
            parts: List[str] = []
            cur = i
            while True:
                j = cur + 1
                while j < n:
                    if code[j] == "\\":
                        if j + 1 < n and code[j + 1] == "\n":
                            line += 1
                        j += 2
                        continue
                    if code[j] == '"':
                        break
                    if code[j] == "\n":
                        line += 1
                    j += 1
                parts.append(unescape_cpp_string(code[cur + 1 : j]))
                end = j + 1
                # Merge adjacent C++ string literals separated by whitespace/comments
                k = end
                k_lines = 0
                while k < n:
                    if code[k] in " \t\r":
                        k += 1
                    elif code[k] == "\n":
                        k += 1
                        k_lines += 1
                    elif code[k] == "/" and k + 1 < n and code[k + 1] == "/":
                        nl = code.find("\n", k + 2)
                        if nl == -1:
                            k = n
                            break
                        k = nl + 1
                        k_lines += 1
                    else:
                        break
                if k < n and code[k] == '"':
                    line += k_lines
                    cur = k
                    continue
                i = end
                break
            results.append((pfx, start_line, "".join(parts), False))
        elif c == "'":
            j = i + 1
            while j < n:
                if code[j] == "\\":
                    j += 2
                    continue
                if code[j] == "'":
                    break
                j += 1
            i = j + 1
        else:
            i += 1
    return results


def collect_source_strings(source_root: Path) -> Tuple[Dict[str, List[Tuple[str, int]]], List[Tuple[str, int, str]]]:
    """
    Walk Source/{src,ui,compare_app} (excluding third_party).
    Returns:
      wrapped: {source_text: [(rel_path, line_no), ...]}
      unwrapped_cjk: [(rel_path, line_no, text), ...]
    """
    wrapped: Dict[str, List[Tuple[str, int]]] = {}
    unwrapped_cjk: List[Tuple[str, int, str]] = []

    for sub in ("src", "ui", "compare_app"):
        base = source_root / sub
        if not base.is_dir():
            continue
        for dp, dn, fn in os.walk(base):
            dn[:] = sorted(d for d in dn if d != "third_party")
            for f in sorted(fn):
                if not f.endswith((".cpp", ".h")):
                    continue
                fp = Path(dp) / f
                rel = fp.relative_to(source_root).as_posix()
                code = fp.read_text(encoding="utf-8")
                for pfx, line_no, val, _is_raw in scan_cpp_strings(code):
                    if not val:
                        continue
                    if WRAPPER_RE.search(pfx):
                        wrapped.setdefault(val, []).append((rel, line_no))
                    elif CJK_RE.search(val):
                        if rel in ALLOWLIST_FILES or val in ALLOWLIST_EXACT_LITERALS:
                            continue
                        unwrapped_cjk.append((rel, line_no, val))
    return wrapped, unwrapped_cjk


def load_ts(ts_path: Path) -> Dict[str, Tuple[str, bool]]:
    """Load compare_en_US.ts into {source: (translation, is_finished)}."""
    entries: Dict[str, Tuple[str, bool]] = {}
    if not ts_path.is_file():
        return entries
    tree = ET.parse(ts_path)
    root = tree.getroot()
    for ctx in root.findall("context"):
        name_el = ctx.find("name")
        if name_el is None or (name_el.text or "") != "Compare":
            continue
        for msg in ctx.findall("message"):
            src_el = msg.find("source")
            tr_el = msg.find("translation")
            if src_el is None or tr_el is None:
                continue
            src = src_el.text or ""
            tr = tr_el.text or ""
            tr_type = tr_el.attrib.get("type", "")
            finished = tr_type != "unfinished" and tr_type != "obsolete" and tr != ""
            entries[src] = (tr, finished)
    return entries


def xml_escape(s: str) -> str:
    return (
        s.replace("&", "&amp;")
        .replace("<", "&lt;")
        .replace(">", "&gt;")
        .replace('"', "&quot;")
        .replace("'", "&apos;")
    )


def write_ts(
    ts_path: Path,
    wrapped: Dict[str, List[Tuple[str, int]]],
    translations: Dict[str, Tuple[str, bool]],
    prune: bool = False,
) -> Tuple[int, int, int]:
    """Write deterministic UTF-8 Qt .ts XML file. Returns (total, finished, unfinished)."""
    all_keys: Set[str] = set(wrapped.keys())
    if not prune:
        all_keys.update(translations.keys())

    sorted_keys = sorted(all_keys)
    lines: List[str] = [
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!DOCTYPE TS>",
        '<TS version="2.1" language="en_US">',
        "<context>",
        "    <name>Compare</name>",
    ]
    finished_cnt = 0
    unfinished_cnt = 0

    for src in sorted_keys:
        tr, is_fin = translations.get(src, ("", False))
        lines.append("    <message>")
        locs = wrapped.get(src, [])
        for rel, ln in locs[:3]:
            lines.append(f'        <location filename="../{xml_escape(rel)}" line="{ln}"/>')
        lines.append(f"        <source>{xml_escape(src)}</source>")
        if is_fin and tr:
            lines.append(f"        <translation>{xml_escape(tr)}</translation>")
            finished_cnt += 1
        elif src not in wrapped:
            lines.append(f'        <translation type="obsolete">{xml_escape(tr)}</translation>')
        else:
            lines.append(f'        <translation type="unfinished">{xml_escape(tr)}</translation>')
            unfinished_cnt += 1
        lines.append("    </message>")

    lines.append("</context>")
    lines.append("</TS>")
    ts_path.parent.mkdir(parents=True, exist_ok=True)
    ts_path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return len(sorted_keys), finished_cnt, unfinished_cnt


def extract_placeholders(s: str) -> List[str]:
    return sorted(set(PLACEHOLDER_RE.findall(s)))


def run_check(source_root: Path, ts_path: Path) -> int:
    wrapped, unwrapped_cjk = collect_source_strings(source_root)
    translations = load_ts(ts_path)

    errors: List[str] = []

    if unwrapped_cjk:
        errors.append(f"UNWRAPPED_CJK_STRINGS={len(unwrapped_cjk)}")
        for rel, ln, val in unwrapped_cjk[:25]:
            preview = val.replace("\n", "\\n")[:80]
            errors.append(f"  [unwrapped] {rel}:{ln}: {preview}")
        if len(unwrapped_cjk) > 25:
            errors.append(f"  ... and {len(unwrapped_cjk) - 25} more unwrapped CJK strings")

    missing = [k for k in sorted(wrapped.keys()) if k not in translations]
    unfinished = [
        k for k in sorted(wrapped.keys()) if k in translations and not translations[k][1]
    ]
    obsolete = [k for k in sorted(translations.keys()) if k not in wrapped]

    cjk_leaks: List[Tuple[str, str]] = []
    placeholder_mismatches: List[Tuple[str, str, List[str], List[str]]] = []

    for src in sorted(wrapped.keys()):
        if src not in translations:
            continue
        tr, is_fin = translations[src]
        if not is_fin:
            continue
        if CJK_RE.search(tr) and tr not in AUTONYM_TRANSLATIONS_ALLOW_CJK:
            cjk_leaks.append((src, tr))
        src_ph = extract_placeholders(src)
        tr_ph = extract_placeholders(tr)
        if src_ph != tr_ph:
            placeholder_mismatches.append((src, tr, src_ph, tr_ph))

    if missing:
        errors.append(f"MISSING_IN_TS={len(missing)}")
        for s in missing[:15]:
            errors.append(f"  [missing] {s.replace(chr(10), '\\\\n')[:80]}")
    if unfinished:
        errors.append(f"UNFINISHED_IN_TS={len(unfinished)}")
        for s in unfinished[:15]:
            errors.append(f"  [unfinished] {s.replace(chr(10), '\\\\n')[:80]}")
    if obsolete:
        errors.append(f"OBSOLETE_IN_TS={len(obsolete)}")
        for s in obsolete[:10]:
            errors.append(f"  [obsolete] {s.replace(chr(10), '\\\\n')[:80]}")
    if cjk_leaks:
        errors.append(f"CJK_IN_EN_TRANSLATION={len(cjk_leaks)}")
        for src, tr in cjk_leaks[:15]:
            errors.append(f"  [cjk-leak] {src[:40]} -> {tr[:40]}")
    if placeholder_mismatches:
        errors.append(f"PLACEHOLDER_MISMATCH={len(placeholder_mismatches)}")
        for src, tr, sp, tp in placeholder_mismatches[:15]:
            errors.append(f"  [placeholder] src={sp} tr={tp} :: {src[:40]} -> {tr[:40]}")

    if errors:
        print("I18N_CHECK=FAIL")
        for e in errors:
            print(e)
        return 1

    print(
        f"I18N_CHECK=PASS; wrapped={len(wrapped)}; translated={len(wrapped)}; "
        f"unwrapped_cjk=0; missing=0; unfinished=0; obsolete=0; cjk_leaks=0; placeholder_mismatch=0"
    )
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Compare i18n extraction, sync, and static audit")
    parser.add_argument("--source-root", default=None, help="Path to Source/ directory")
    parser.add_argument("--ts", default=None, help="Path to compare_en_US.ts")
    parser.add_argument("--extract", action="store_true", help="Report extracted string statistics")
    parser.add_argument("--out-json", default=None, help="Write extracted strings to JSON")
    parser.add_argument("--sync", action="store_true", help="Sync extracted strings into compare_en_US.ts")
    parser.add_argument("--apply-dict", default=None, help="Apply {source: en_translation} JSON during --sync")
    parser.add_argument("--prune", action="store_true", help="Remove obsolete entries not found in source")
    parser.add_argument("--dump-missing", default=None, help="Dump missing/unfinished source strings to JSON")
    parser.add_argument("--check", action="store_true", help="Run strict static i18n audit")
    args = parser.parse_args()

    script_dir = Path(__file__).resolve().parent
    source_root = Path(args.source_root) if args.source_root else script_dir.parent
    ts_path = Path(args.ts) if args.ts else (source_root / "translations" / "compare_en_US.ts")

    if args.check:
        return run_check(source_root, ts_path)

    wrapped, unwrapped_cjk = collect_source_strings(source_root)

    if args.extract:
        print(
            f"I18N_EXTRACT: wrapped_unique={len(wrapped)}; "
            f"wrapped_occurrences={sum(len(v) for v in wrapped.values())}; "
            f"unwrapped_cjk={len(unwrapped_cjk)}"
        )
        if args.out_json:
            Path(args.out_json).write_text(
                json.dumps(sorted(wrapped.keys()), ensure_ascii=False, indent=2),
                encoding="utf-8",
            )
        return 0

    if args.sync:
        translations = load_ts(ts_path)
        if args.apply_dict:
            dict_data = json.loads(Path(args.apply_dict).read_text(encoding="utf-8"))
            applied = 0
            for k, v in dict_data.items():
                if isinstance(v, str) and v != "":
                    translations[k] = (v, True)
                    applied += 1
            print(f"Applied {applied} translations from {args.apply_dict}")
        total, fin, unfin = write_ts(ts_path, wrapped, translations, prune=args.prune)
        print(f"I18N_SYNC: total={total}; finished={fin}; unfinished={unfin}; unwrapped_cjk={len(unwrapped_cjk)}")
        return 0

    if args.dump_missing:
        translations = load_ts(ts_path)
        missing = [
            k for k in sorted(wrapped.keys())
            if k not in translations or not translations[k][1]
        ]
        Path(args.dump_missing).write_text(
            json.dumps(missing, ensure_ascii=False, indent=2),
            encoding="utf-8",
        )
        print(f"Dumped {len(missing)} missing/unfinished strings to {args.dump_missing}")
        return 0

    parser.print_help()
    return 0


if __name__ == "__main__":
    sys.exit(main())
