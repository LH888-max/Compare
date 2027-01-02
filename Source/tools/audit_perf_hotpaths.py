#!/usr/bin/env python3
"""Fast (<0.5s), zero-dependency static hotpath & UX contract auditor for Compare.

Enforces the 23 rules defined in Source/docs/PERFORMANCE_AND_UX_CONTRACT.md & v9.2.0 Pit-of-Success guards.
Designed for ultra-compact, low-token output and ledger-based ratcheting.
"""
from __future__ import annotations

import argparse
import datetime
import json
import pathlib
import re
import sys
import time
from dataclasses import dataclass

REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE_ROOT = REPO_ROOT / "Source"

RULE_BATCH: dict[str, str] = {
    "UI_DOUBLE_STYLESHEET": "Batch-1",
    "QAPP_FILTER_LATE_TYPE_CHECK": "Batch-1",
    "SMOOTH_SCROLL_NO_SLIDER_CANCEL": "Batch-1",
    "PAIRED_VIEW_UNFIXED_ROW_HEIGHT": "Batch-1",
    "TEXT_DUPLICATE_ESC_SHORTCUT": "Batch-1",
    "CHUNKS_PER_CALL_OPEN_CLOSE": "Batch-2",
    "HEX_PER_BYTE_UNDO_CMD": "Batch-2",
    "IMAGE_UNCACHED_CHECKERBOARD_LOOP": "Batch-2",
    "OVERVIEW_UNCACHED_PAINT_LOOP": "Batch-2",
    "UI_TO_PLAIN_TEXT_ISEMPTY": "Batch-3",
    "UNBOUNDED_TREE_EXPAND_ALL": "Batch-3",
    "UI_DATA_HOT_ALLOC_OR_IO": "Batch-4",
    "UI_LARGE_VIEW_NON_VIRTUAL": "Batch-4",
    "WORKFLOW_WINDOW_SCOPE_SHORTCUT": "Batch-5",
    "SMOOTH_SCROLL_PER_ITEM_MISMATCH": "v8.0.1-Batch-4",
    "UI_FORBIDDEN_ENGINE_KNOB": "v8.0.1-Batch-4",
    "THEME_SWITCH_REENTRANT_OR_UNCACHED": "v8.0.1-Batch-4",
    "UNESCAPED_RICH_TOOLTIP": "v8.0.1-Batch-4",
    "UNBOUNDED_VIEW_RESIZE_TO_CONTENTS": "v8.0.1-Batch-4",
    "UI_RAW_QPRINTER_CONSTRUCTION": "v9.1.0-Toolchain",
    "WORKFLOWUX_DEAD_API": "v9.2.0-Batch-2",
    "UI_BYPASS_SHELL_HEADER_OR_PROGRESS": "v9.2.0-Batch-2",
    "TEST_HARDCODED_QWAIT": "v9.2.0-Batch-2",
}


@dataclass(frozen=True)
class Finding:
    rule: str
    path: str
    line: int
    detail: str


def strip_comments(code: str) -> str:
    """Replace comments with spaces/newlines preserving exact line numbers."""
    out: list[str] = []
    i = 0
    n = len(code)
    in_str = False
    str_ch = ""
    while i < n:
        ch = code[i]
        nxt = code[i + 1] if i + 1 < n else ""
        if in_str:
            out.append(ch)
            if ch == "\\" and i + 1 < n:
                out.append(nxt)
                i += 2
                continue
            if ch == str_ch:
                in_str = False
            i += 1
            continue
        if ch in ('"', "'"):
            in_str = True
            str_ch = ch
            out.append(ch)
            i += 1
            continue
        if ch == "/" and nxt == "/":
            while i < n and code[i] != "\n":
                out.append(" ")
                i += 1
            continue
        if ch == "/" and nxt == "*":
            out.append("  ")
            i += 2
            while i < n and not (code[i] == "*" and i + 1 < n and code[i + 1] == "/"):
                out.append("\n" if code[i] == "\n" else " ")
                i += 1
            if i + 1 < n:
                out.append("  ")
                i += 2
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def extract_brace_body(code: str, open_brace_idx: int) -> tuple[str, int] | None:
    if open_brace_idx < 0 or open_brace_idx >= len(code) or code[open_brace_idx] != "{":
        return None
    depth = 0
    i = open_brace_idx
    n = len(code)
    in_str = False
    str_ch = ""
    while i < n:
        ch = code[i]
        if in_str:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == str_ch:
                in_str = False
            i += 1
            continue
        if ch in ('"', "'"):
            in_str = True
            str_ch = ch
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return code[open_brace_idx : i + 1], i + 1
        i += 1
    return None


def find_function_bodies(code: str, sig_pattern: str) -> list[tuple[int, str]]:
    """Return list of (body_start_offset, body_text) for definitions matching sig_pattern."""
    results: list[tuple[int, str]] = []
    for m in re.finditer(sig_pattern, code, re.MULTILINE):
        brace = code.find("{", m.end())
        semi = code.find(";", m.end())
        if brace == -1 or (semi != -1 and semi < brace):
            continue
        extracted = extract_brace_body(code, brace)
        if extracted:
            body, _ = extracted
            results.append((brace, body))
    return results


def rel_posix(path: pathlib.Path, root: pathlib.Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def check_double_stylesheet(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    pat = re.compile(r"\bsetStyleSheet\s*\(")
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/shell/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        for m in pat.finditer(clean):
            findings.append(Finding(
                "UI_DOUBLE_STYLESHEET", rel, line_of(clean, m.start()),
                "setStyleSheet() in shell causes duplicate QStyleSheetStyle cascade"
            ))
    return findings


def check_qapp_filter_late_type(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.endswith(("comparewindow_events.cpp", "windowdroprouter.cpp")):
            continue
        clean = strip_comments(raw)
        sigs = (
            r"\bCompareWindow::eventFilter\s*\([^)]*\)"
            if rel.endswith("comparewindow_events.cpp")
            else r"\bWindowDropRouter::handleWidgetDragDropFilter\s*\([^)]*\)"
        )
        for body_start, body in find_function_bodies(clean, sigs):
            type_m = re.search(r"event->type\s*\(\s*\)", body)
            heavy_m = re.search(
                r"\b(dropWorkflowPage|dynamic_cast<IWorkflowPage|parentWidget\s*\(\s*\))\b",
                body,
            )
            if heavy_m and (type_m is None or heavy_m.start() < type_m.start()):
                findings.append(Finding(
                    "QAPP_FILTER_LATE_TYPE_CHECK", rel,
                    line_of(clean, body_start + heavy_m.start()),
                    f"{heavy_m.group(1)} runs before event->type() early-exit"
                ))
    return findings


def check_to_plain_text_isempty(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    pat = re.compile(r"\btoPlainText\s*\(\s*\)\s*\.\s*isEmpty\s*\(")
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/"):
            continue
        clean = strip_comments(raw)
        for m in pat.finditer(clean):
            findings.append(Finding(
                "UI_TO_PLAIN_TEXT_ISEMPTY", rel, line_of(clean, m.start()),
                "toPlainText().isEmpty() deep-copies entire document"
            ))
    return findings


def check_large_view_non_virtual(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    large_view_stems = (
        "foldermergepage",
        "foldersyncpanel",
        "archivecomparepage",
        "textmergepage",
        "textmergevisualcontroller",
    )
    pat = re.compile(r"\bQ(Table|Tree)Widget\b")
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/"):
            continue
        name = pathlib.Path(rel).name.lower()
        if not any(name.startswith(s) for s in large_view_stems):
            continue
        clean = strip_comments(raw)
        seen_lines: set[int] = set()
        for m in pat.finditer(clean):
            ln = line_of(clean, m.start())
            if ln not in seen_lines:
                seen_lines.add(ln)
                findings.append(Finding(
                    "UI_LARGE_VIEW_NON_VIRTUAL", rel, ln,
                    f"non-virtual {m.group(0)} in high-row-count workflow view"
                ))
    return findings


def check_data_hot_alloc_or_io(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    hot_pat = re.compile(
        r"\b(QRegularExpression|QSettings|QFileInfo\s*\(|QFile\s+[A-Za-z_]|formatTimestampMs\s*\()"
        r"|\.toCaseFolded\s*\("
    )
    fn_sig = r"(?:::(?:data|paintEvent)\s*\([^)]*\)(?:\s*const)?)"
    helper_def_re = re.compile(
        r"(?:^|\n)[ \t]*(?:static[ \t]+|inline[ \t]+)?[A-Za-z0-9_:<>*& \t]+[ \t]+"
        r"(?:[A-Za-z_][A-Za-z0-9_]*::)?([A-Za-z_][A-Za-z0-9_]*)\s*\([^;{}]*\)\s*(?:const)?\s*\{"
    )
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        hot_bodies = find_function_bodies(clean, fn_sig)
        if not hot_bodies:
            continue
        # Index local helper functions defined in the same translation unit.
        helpers: dict[str, tuple[int, str]] = {}
        for hm in helper_def_re.finditer(clean):
            hname = hm.group(1)
            if hname in ("if", "for", "while", "switch", "catch", "data", "paintEvent"):
                continue
            brace = hm.end() - 1
            extracted = extract_brace_body(clean, brace)
            if extracted:
                helpers[hname] = (brace, extracted[0])

        reported: set[tuple[int, str]] = set()
        for body_start, body in hot_bodies:
            for m in hot_pat.finditer(body):
                ln = line_of(clean, body_start + m.start())
                tok = m.group(0).strip()
                if (ln, tok) not in reported:
                    reported.add((ln, tok))
                    findings.append(Finding(
                        "UI_DATA_HOT_ALLOC_OR_IO", rel, ln,
                        f"hot-path allocation/IO '{tok}' inside data()/paintEvent()"
                    ))
            # One-hop check into file-local helpers directly invoked by data()/paintEvent()
            for hname, (hstart, hbody) in helpers.items():
                if re.search(rf"\b{re.escape(hname)}\s*\(", body):
                    for m in hot_pat.finditer(hbody):
                        ln = line_of(clean, hstart + m.start())
                        tok = m.group(0).strip()
                        if (ln, tok) not in reported:
                            reported.add((ln, tok))
                            findings.append(Finding(
                                "UI_DATA_HOT_ALLOC_OR_IO", rel, ln,
                                f"hot-path '{tok}' in helper {hname}() called from data()/paintEvent()"
                            ))
    return findings


def check_chunks_open_close(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.endswith("qhexedit2/chunks.cpp"):
            continue
        clean = strip_comments(raw)
        for body_start, body in find_function_bodies(clean, r"\bChunks::data\s*\([^)]*\)\s*const"):
            for m in re.finditer(r"_ioDevice->open\s*\(", body):
                findings.append(Finding(
                    "CHUNKS_PER_CALL_OPEN_CLOSE", rel,
                    line_of(clean, body_start + m.start()),
                    "Chunks::data() opens/closes _ioDevice on every read"
                ))
    return findings


def check_hex_per_byte_undo(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.endswith("qhexedit2/commands.cpp"):
            continue
        clean = strip_comments(raw)
        sig = r"\bUndoStack::(?:insert|removeAt|overwrite)\s*\([^)]*\)"
        for body_start, body in find_function_bodies(clean, sig):
            if "for" in body:
                for m in re.finditer(r"\bnew\s+CharCommand\s*\(", body):
                    findings.append(Finding(
                        "HEX_PER_BYTE_UNDO_CMD", rel,
                        line_of(clean, body_start + m.start()),
                        "per-byte new CharCommand() inside range loop"
                    ))
    return findings


def find_for_bodies(code: str) -> list[tuple[int, str]]:
    """Find all `for (...) { ... }` blocks with balanced parentheses."""
    out: list[tuple[int, str]] = []
    n = len(code)
    for m in re.finditer(r"\bfor\s*\(", code):
        p = m.end() - 1
        depth = 0
        while p < n:
            if code[p] == "(":
                depth += 1
            elif code[p] == ")":
                depth -= 1
                if depth == 0:
                    p += 1
                    break
            p += 1
        while p < n and code[p].isspace():
            p += 1
        if p < n and code[p] == "{":
            ex = extract_brace_body(code, p)
            if ex:
                out.append((m.start(), ex[0]))
    return out


def check_image_checkerboard_loop(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/image/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        seen_lines: set[int] = set()
        for start_pos, outer_body in find_for_bodies(clean):
            for _, inner_body in find_for_bodies(outer_body[1:]):
                if re.search(r"\bfillRect\s*\(", inner_body):
                    ln = line_of(clean, start_pos)
                    if ln not in seen_lines:
                        seen_lines.add(ln)
                        findings.append(Finding(
                            "IMAGE_UNCACHED_CHECKERBOARD_LOOP", rel, ln,
                            "nested for-loop fillRect checkerboard (use tiled QBrush)"
                        ))
                    break
    return findings


def check_overview_uncached_paint(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    targets = (
        "diffoverviewwidget.cpp",
        "pairedresultview_overview.cpp",
        "tableoverviewbar.cpp",
        "textminimapwidget.cpp",
    )
    loop_re = re.compile(
        r"\bfor\s*\([^)]*\b(differences_|diffEntries_|diffRows_|diffMarks_)\b"
    )
    for rel, raw in files.items():
        if not rel.endswith(targets):
            continue
        clean = strip_comments(raw)
        for body_start, body in find_function_bodies(clean, r"::paintEvent\s*\([^)]*\)"):
            if "drawPixmap" in body:
                continue
            m = loop_re.search(body)
            if m:
                findings.append(Finding(
                    "OVERVIEW_UNCACHED_PAINT_LOOP", rel,
                    line_of(clean, body_start + m.start()),
                    f"uncached O(D) loop over {m.group(1)} inside paintEvent()"
                ))
    return findings


def check_duplicate_esc_shortcut(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    esc_re = re.compile(r"QShortcut\s*\(\s*QKeySequence\s*\(\s*Qt::Key_Escape\s*\)|QShortcut\s*\(\s*Qt::Key_Escape")
    # Track TextComparePage + TextCompareMenuBar + TextFindBar and TextMergePage + TextFindBar
    esc_hits: dict[str, list[int]] = {}
    std_esc_pages: dict[str, int] = {}
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/text/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        for m in esc_re.finditer(clean):
            esc_hits.setdefault(rel, []).append(line_of(clean, m.start()))
        m_std = re.search(r"workflowux::installStandardShortcuts\s*\(", clean)
        if m_std:
            std_esc_pages[rel] = line_of(clean, m_std.start())

    findbar_has_esc = any(k.endswith("textfindbar.cpp") for k in esc_hits)
    menubar_esc = [(k, v[0]) for k, v in esc_hits.items() if k.endswith("textcomparemenubar.cpp")]

    for rel, ln in std_esc_pages.items():
        if rel.endswith("textcomparepage.cpp") and (findbar_has_esc or menubar_esc):
            findings.append(Finding(
                "TEXT_DUPLICATE_ESC_SHORTCUT", rel, ln,
                "TextComparePage registers multiple active Key_Escape QShortcuts (ambiguous Esc)"
            ))
        if rel.endswith("textmergepage.cpp") and findbar_has_esc:
            findings.append(Finding(
                "TEXT_DUPLICATE_ESC_SHORTCUT", rel, ln,
                "TextMergePage + TextFindBar register duplicate active Key_Escape QShortcuts"
            ))
    return findings


def check_workflow_window_scope_shortcut(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    # 1) QAbstractButton::setShortcut or bindCustomShortcut(button, "prevDiff"/"nextDiff") defaults to WindowShortcut
    btn_re = re.compile(
        r'bindCustomShortcut\s*\(\s*(?:previousButton_|nextButton_)\s*,\s*QStringLiteral\s*\(\s*"(?:prevDiff|nextDiff)"'
        r'|useBothRightFirstButton_->setShortcut\s*\('
    )
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        for m in btn_re.finditer(clean):
            findings.append(Finding(
                "WORKFLOW_WINDOW_SCOPE_SHORTCUT", rel, line_of(clean, m.start()),
                "workflow button shortcut defaults to Qt::WindowShortcut (collides in split view)"
            ))
        if rel.endswith("foldermergepage.cpp"):
            for m in re.finditer(
                r"(?:bindCustomShortcut\s*\(\s*(prevConflictAct|nextConflictAct)|(prevConflictAct|nextConflictAct)->setShortcut\s*\()",
                clean,
            ):
                act = m.group(1) or m.group(2)
                window = clean[m.start() : m.start() + 300]
                if "WidgetWithChildrenShortcut" not in window:
                    findings.append(Finding(
                        "WORKFLOW_WINDOW_SCOPE_SHORTCUT", rel, line_of(clean, m.start()),
                        f"{act} missing Qt::WidgetWithChildrenShortcut"
                    ))
    return findings


def check_smooth_scroll_cancel(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.endswith("smoothscroll.cpp"):
            continue
        clean = strip_comments(raw)
        if "SmoothScrollAnimator" in clean and "sliderPressed" not in clean:
            m = re.search(r"class\s+SmoothScrollAnimator", clean)
            ln = line_of(clean, m.start()) if m else 1
            findings.append(Finding(
                "SMOOTH_SCROLL_NO_SLIDER_CANCEL", rel, ln,
                "SmoothScrollAnimator does not stop on QScrollBar::sliderPressed"
            ))
    return findings


def check_paired_view_fixed_height(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.endswith("pairedresultview.cpp"):
            continue
        clean = strip_comments(raw)
        for body_start, body in find_function_bodies(clean, r"\bconfigureTable\s*\([^)]*\)"):
            if "verticalHeader()" in body and "QHeaderView::Fixed" not in body:
                findings.append(Finding(
                    "PAIRED_VIEW_UNFIXED_ROW_HEIGHT", rel, line_of(clean, body_start),
                    "configureTable() missing verticalHeader()->setSectionResizeMode(QHeaderView::Fixed)"
                ))
    return findings


def check_unbounded_tree_expand_all(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.endswith("structuredtreepanel.cpp"):
            continue
        clean = strip_comments(raw)
        for body_start, body in find_function_bodies(
            clean, r"\bStructuredTreePanel::(?:rebuildDiff|applyFilterAndSearch)\s*\([^)]*\)"
        ):
            m = re.search(r"treeView_->expandAll\s*\(\s*\)", body)
            if m:
                prefix = body[: m.start()]
                if not re.search(r"kMaxAutoExpand|nodeCount|totalNodes|<=\s*\d{3,4}", prefix):
                    findings.append(Finding(
                        "UNBOUNDED_TREE_EXPAND_ALL", rel,
                        line_of(clean, body_start + m.start()),
                        "unbounded treeView_->expandAll() in rebuildDiff() stalls large trees"
                    ))
    return findings


def check_smooth_scroll_per_item_mismatch(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    per_item_re = re.compile(r"\bScrollPerItem\b")
    paired_views = ("pairedresultview.cpp", "tablegridview.cpp")
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        for m in per_item_re.finditer(clean):
            findings.append(Finding(
                "SMOOTH_SCROLL_PER_ITEM_MISMATCH", rel, line_of(clean, m.start()),
                "ScrollPerItem conflicts with pixel-level smooth scrolling (use ScrollPerPixel)"
            ))
        if rel.endswith(paired_views) and "smoothscroll::install" in clean and "smoothscroll::linkPair" not in clean:
            m = re.search(r"smoothscroll::install\s*\(", clean)
            findings.append(Finding(
                "SMOOTH_SCROLL_PER_ITEM_MISMATCH", rel, line_of(clean, m.start()) if m else 1,
                "paired smoothscroll view missing smoothscroll::linkPair()"
            ))
        if "smoothscroll::install" in clean and re.search(r"\bnew\s+Q(Table|Tree|List)View\b", clean):
            if "ScrollPerPixel" not in clean:
                m = re.search(r"smoothscroll::install\s*\(", clean)
                findings.append(Finding(
                    "SMOOTH_SCROLL_PER_ITEM_MISMATCH", rel, line_of(clean, m.start()) if m else 1,
                    "smoothscroll::install() on item view without ScrollPerPixel"
                ))
    return findings


def check_ui_forbidden_engine_knob(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    forbidden_re = re.compile(
        r"块 MB|排序内存|重同步窗口|记录上限|单记录字节|上限与性能|外部排序临时|歪斜容差|达到上限后提前停止|差异上限设为"
    )
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/"):
            continue
        clean = strip_comments(raw)
        for m in forbidden_re.finditer(clean):
            findings.append(Finding(
                "UI_FORBIDDEN_ENGINE_KNOB", rel, line_of(clean, m.start()),
                f"forbidden low-level engine knob text '{m.group(0)}' exposed in UI"
            ))
    return findings


def check_theme_switch_reentrant_or_uncached(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        if rel.endswith("apptheme.cpp"):
            for body_start, body in find_function_bodies(clean, r"\bsyncColorScheme\s*\([^)]*\)"):
                if "colorSchemeSyncGuard" not in body:
                    findings.append(Finding(
                        "THEME_SWITCH_REENTRANT_OR_UNCACHED", rel, line_of(clean, body_start),
                        "syncColorScheme() missing colorSchemeSyncGuard reentrancy guard"
                    ))
            for body_start, body in find_function_bodies(clean, r"\bsetMode\s*\([^)]*\)"):
                if re.search(r"\binvalidateThemeCaches\s*\(|\bsetStyleSheet\s*\(", body):
                    findings.append(Finding(
                        "THEME_SWITCH_REENTRANT_OR_UNCACHED", rel, line_of(clean, body_start),
                        "setMode() unconditionally invalidates QSS cache or calls setStyleSheet()"
                    ))
        elif rel.endswith("comparewindow_events.cpp"):
            for body_start, body in find_function_bodies(clean, r"\bCompareWindow::applyStyle\s*\([^)]*\)"):
                if "applyingStyle_" not in body or "lastAppliedDark_" not in body or "setUpdatesEnabled" not in body:
                    findings.append(Finding(
                        "THEME_SWITCH_REENTRANT_OR_UNCACHED", rel, line_of(clean, body_start),
                        "CompareWindow::applyStyle() missing reentrancy guard, same-lightness short-circuit, or update batching"
                    ))
        elif rel.startswith("Source/ui/text/"):
            for body_start, body in find_function_bodies(clean, r"::applyPreferences\s*\([^)]*\)"):
                m = re.search(r"\brehighlightAll\s*\(|->rehighlight\s*\(", body)
                if m:
                    findings.append(Finding(
                        "THEME_SWITCH_REENTRANT_OR_UNCACHED", rel, line_of(clean, body_start + m.start()),
                        "synchronous full-document rehighlight() inside applyPreferences() stalls theme switch"
                    ))
    return findings


def check_unescaped_rich_tooltip(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    show_re = re.compile(r"\bQToolTip::showText\s*\(([^;]*)\)")
    safe_re = re.compile(r"escapePlainToolTip\s*\(|toHtmlEscaped\s*\(|convertFromPlainText\s*\(|QString\s*\(\s*\)")
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        for m in show_re.finditer(clean):
            args_text = m.group(1)
            if not safe_re.search(args_text):
                findings.append(Finding(
                    "UNESCAPED_RICH_TOOLTIP", rel, line_of(clean, m.start()),
                    "QToolTip::showText() without HTML/plain-text escaping (use workflowux::showPlainToolTip)"
                ))
    return findings


def check_unbounded_view_resize_to_contents(files: dict[str, str]) -> list[Finding]:
    findings: list[Finding] = []
    # Small bounded metadata/config dialogs (<20 rows) permitted to size fixed label columns.
    small_dialog_allowlist = {
        "Source/ui/folder/folderalignoverridedialog.cpp",
        "Source/ui/image/imagemetadatapanel.cpp",
        "Source/ui/shell/settingsdialog.cpp",
        "Source/ui/table/tablehelpers_ui.cpp",
        "Source/ui/text/externalconverterdialog.cpp",
    }
    resize_call_re = re.compile(r"\bresizeColumnsToContents\s*\(")
    resize_mode_re = re.compile(r"\bQHeaderView::ResizeToContents\b")
    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith(".cpp"):
            continue
        clean = strip_comments(raw)
        for m in resize_call_re.finditer(clean):
            findings.append(Finding(
                "UNBOUNDED_VIEW_RESIZE_TO_CONTENTS", rel, line_of(clean, m.start()),
                "resizeColumnsToContents() triggers O(N) full-table measurement"
            ))
        if rel not in small_dialog_allowlist:
            for m in resize_mode_re.finditer(clean):
                findings.append(Finding(
                    "UNBOUNDED_VIEW_RESIZE_TO_CONTENTS", rel, line_of(clean, m.start()),
                    "QHeaderView::ResizeToContents in unbounded data view causes O(N) layout stalls"
                ))
    return findings


def check_raw_qprinter_construction(files: dict[str, str]) -> list[Finding]:
    """Forbid raw QPrinter construction outside printbus.cpp (prevents 80s Windows Print Spooler stalls)."""
    findings: list[Finding] = []
    allowlist = {"Source/ui/kit/printbus.cpp"}
    raw_ctor_re = re.compile(
        r"(?:\bnew\s+QPrinter\b|\bstd::make_(?:unique|shared)\s*<\s*QPrinter\s*>|"
        r"(?:^|[;{}\n])\s*(?:const\s+)?QPrinter\s+[A-Za-z_]\w*\s*(?:\(|;|\{))",
        re.MULTILINE,
    )

    def scan_text(rel: str, raw: str) -> None:
        if rel in allowlist or "QPrinter" not in raw:
            return
        clean = strip_comments(raw)
        for m in raw_ctor_re.finditer(clean):
            findings.append(Finding(
                "UI_RAW_QPRINTER_CONSTRUCTION", rel, line_of(clean, m.start()),
                "Raw QPrinter construction bypasses printbus::createPreviewPrinter() and may hang on offline default printers"
            ))

    for rel, raw in files.items():
        if (rel.startswith("Source/ui/") or rel.startswith("Source/tests/")) and rel.endswith((".cpp", ".h")):
            scan_text(rel, raw)

    # During full repo scans (files only holds ui/ + qhexedit2), also guard Source/tests/.
    if len(files) > 10 and not any(k.startswith("Source/tests/") for k in files):
        tests_dir = SOURCE_ROOT / "tests"
        if tests_dir.exists():
            for ext in ("*.cpp", "*.h"):
                for p in sorted(tests_dir.rglob(ext)):
                    scan_text(rel_posix(p, REPO_ROOT), p.read_text(encoding="utf-8", errors="replace"))
    return findings


def check_workflowux_dead_api(files: dict[str, str]) -> list[Finding]:
    """Forbid zero-caller dead public utility functions in Source/ui/kit/workflowux.h."""
    findings: list[Finding] = []
    hdr_key = "Source/ui/kit/workflowux.h"
    if hdr_key not in files:
        return findings
    clean_hdr = strip_comments(files[hdr_key])
    ns_m = re.search(r"\bnamespace\s+workflowux\s*\{", clean_hdr)
    if not ns_m:
        return findings
    extracted = extract_brace_body(clean_hdr, ns_m.end() - 1)
    if not extracted:
        return findings
    ns_body, _ = extracted
    # Strip class/struct/enum definitions so we only inspect top-level namespace functions.
    top_level = re.sub(r"\b(?:class|struct|enum(?:\s+class)?)\s+[A-Za-z_]\w*[^{;]*\{[^{}]*\}\s*;", "", ns_body, flags=re.DOTALL)
    # Remove nested blocks inside remaining class definitions if any.
    fn_re = re.compile(
        r"(?:^|[\n{;])[ \t]*(?:[A-Za-z_][A-Za-z0-9_:<>*& \t]+?)[ \t]+([a-z][A-Za-z0-9_]*)\s*\([^;{}]*\)\s*;",
        re.MULTILINE,
    )
    declared: dict[str, int] = {}
    for m in fn_re.finditer(top_level):
        name = m.group(1)
        if name not in declared:
            pos_in_hdr = clean_hdr.find(f"{name}(", ns_m.start())
            declared[name] = line_of(clean_hdr, pos_in_hdr if pos_in_hdr >= 0 else ns_m.start())

    if not declared:
        return findings

    ui_chunks: list[str] = []
    for rel, raw in files.items():
        if rel == hdr_key or rel.startswith("Source/ui/kit/workflowux"):
            continue
        if rel.startswith(("Source/ui/", "Source/compare_app/", "Source/tests/")):
            ui_chunks.append(raw)
    ui_blob = "\n".join(ui_chunks)

    remaining = {
        fn_name: ln
        for fn_name, ln in declared.items()
        if not re.search(rf"\b{re.escape(fn_name)}\s*\(", ui_blob)
    }
    if remaining and len(files) > 10:
        extra_chunks: list[str] = []
        for extra_dir in (SOURCE_ROOT / "compare_app", SOURCE_ROOT / "tests"):
            if extra_dir.exists():
                for ext in ("*.cpp", "*.h"):
                    for p in sorted(extra_dir.rglob(ext)):
                        rel_p = rel_posix(p, REPO_ROOT)
                        if rel_p not in files:
                            extra_chunks.append(p.read_text(encoding="utf-8", errors="replace"))
        extra_blob = "\n".join(extra_chunks)
        remaining = {
            fn_name: ln
            for fn_name, ln in remaining.items()
            if not re.search(rf"\b{re.escape(fn_name)}\s*\(", extra_blob)
        }

    for fn_name, ln in remaining.items():
        findings.append(Finding(
            "WORKFLOWUX_DEAD_API", hdr_key, ln,
            f"workflowux::{fn_name}() has 0 callers outside workflowux* (wire it or make it file-local)"
        ))
    return findings


def check_bypass_shell_header_or_progress(files: dict[str, str]) -> list[Finding]:
    """Forbid hand-written pathFrame, ShellStatus progress height overrides, manual progress show/hide, and legacy rulesWidget_."""
    findings: list[Finding] = []
    allow_progress = {
        "Source/ui/kit/workflowux.cpp",
        "Source/ui/kit/shellstatus.h",
    }
    path_frame_re = re.compile(r'setObjectName\s*\(\s*QStringLiteral\s*\(\s*"pathFrame"\s*\)|QFrame#pathFrame\b')
    progress_height_re = re.compile(r"\b(?:progressBar_?|progress_?)\s*->\s*set(?:Minimum|Maximum|Fixed)Height\s*\(")
    progress_vis_re = re.compile(r"\b(?:progressBar_?|progress_?)\s*->\s*(?:show|hide|setVisible)\s*\(")
    legacy_rules_re = re.compile(r'\brulesWidget_\b|"mergeRulesWidget"')

    for rel, raw in files.items():
        if not rel.startswith("Source/ui/") or not rel.endswith((".cpp", ".h")):
            continue
        clean = strip_comments(raw)
        for m in path_frame_re.finditer(clean):
            findings.append(Finding(
                "UI_BYPASS_SHELL_HEADER_OR_PROGRESS", rel, line_of(clean, m.start()),
                "hand-written pathFrame bypasses workflowux::CompareShellHeader (#sessionPathBar)"
            ))
        if rel not in allow_progress:
            for m in progress_height_re.finditer(clean):
                findings.append(Finding(
                    "UI_BYPASS_SHELL_HEADER_OR_PROGRESS", rel, line_of(clean, m.start()),
                    "business page overrides ShellStatus 14px progress bar height"
                ))
            for m in progress_vis_re.finditer(clean):
                findings.append(Finding(
                    "UI_BYPASS_SHELL_HEADER_OR_PROGRESS", rel, line_of(clean, m.start()),
                    "manual progressBar show()/hide() bypasses ShellStatus automatic visibility"
                ))
        for m in legacy_rules_re.finditer(clean):
            findings.append(Finding(
                "UI_BYPASS_SHELL_HEADER_OR_PROGRESS", rel, line_of(clean, m.start()),
                "legacy inline rulesWidget_ bypasses unified SessionRulesDialog"
            ))
    return findings


def check_test_hardcoded_qwait(files: dict[str, str]) -> list[Finding]:
    """Zero-tolerance lock on QTest::qWait/QThread::msleep/sleep_for in Source/tests/."""
    findings: list[Finding] = []
    qwait_re = re.compile(r"\b(?:QTest::qWait|QThread::msleep|std::this_thread::sleep_for)\s*\(")

    def scan_text(rel: str, raw: str) -> None:
        if "qWait" not in raw and "msleep" not in raw and "sleep_for" not in raw:
            return
        clean = strip_comments(raw)
        for m in qwait_re.finditer(clean):
            findings.append(Finding(
                "TEST_HARDCODED_QWAIT", rel, line_of(clean, m.start()),
                "hardcoded sleep/qWait in test (prefer deterministic QTest::qWaitFor / QTRY_* / QSemaphore)"
            ))

    scanned_tests = False
    for rel, raw in files.items():
        if rel.startswith("Source/tests/") and rel.endswith((".cpp", ".h")):
            scanned_tests = True
            scan_text(rel, raw)

    if len(files) > 10 and not scanned_tests:
        tests_dir = SOURCE_ROOT / "tests"
        if tests_dir.exists():
            for ext in ("*.cpp", "*.h"):
                for p in sorted(tests_dir.rglob(ext)):
                    scan_text(rel_posix(p, REPO_ROOT), p.read_text(encoding="utf-8", errors="replace"))
    return findings


ALL_CHECKS = [
    ("UI_DOUBLE_STYLESHEET", check_double_stylesheet),
    ("QAPP_FILTER_LATE_TYPE_CHECK", check_qapp_filter_late_type),
    ("UI_TO_PLAIN_TEXT_ISEMPTY", check_to_plain_text_isempty),
    ("UI_LARGE_VIEW_NON_VIRTUAL", check_large_view_non_virtual),
    ("UI_DATA_HOT_ALLOC_OR_IO", check_data_hot_alloc_or_io),
    ("CHUNKS_PER_CALL_OPEN_CLOSE", check_chunks_open_close),
    ("HEX_PER_BYTE_UNDO_CMD", check_hex_per_byte_undo),
    ("IMAGE_UNCACHED_CHECKERBOARD_LOOP", check_image_checkerboard_loop),
    ("OVERVIEW_UNCACHED_PAINT_LOOP", check_overview_uncached_paint),
    ("TEXT_DUPLICATE_ESC_SHORTCUT", check_duplicate_esc_shortcut),
    ("WORKFLOW_WINDOW_SCOPE_SHORTCUT", check_workflow_window_scope_shortcut),
    ("SMOOTH_SCROLL_NO_SLIDER_CANCEL", check_smooth_scroll_cancel),
    ("PAIRED_VIEW_UNFIXED_ROW_HEIGHT", check_paired_view_fixed_height),
    ("UNBOUNDED_TREE_EXPAND_ALL", check_unbounded_tree_expand_all),
    ("SMOOTH_SCROLL_PER_ITEM_MISMATCH", check_smooth_scroll_per_item_mismatch),
    ("UI_FORBIDDEN_ENGINE_KNOB", check_ui_forbidden_engine_knob),
    ("THEME_SWITCH_REENTRANT_OR_UNCACHED", check_theme_switch_reentrant_or_uncached),
    ("UNESCAPED_RICH_TOOLTIP", check_unescaped_rich_tooltip),
    ("UNBOUNDED_VIEW_RESIZE_TO_CONTENTS", check_unbounded_view_resize_to_contents),
    ("UI_RAW_QPRINTER_CONSTRUCTION", check_raw_qprinter_construction),
    ("WORKFLOWUX_DEAD_API", check_workflowux_dead_api),
    ("UI_BYPASS_SHELL_HEADER_OR_PROGRESS", check_bypass_shell_header_or_progress),
    ("TEST_HARDCODED_QWAIT", check_test_hardcoded_qwait),
]


def load_source_files() -> dict[str, str]:
    files: dict[str, str] = {}
    ui_dir = SOURCE_ROOT / "ui"
    for ext in ("*.cpp", "*.h"):
        for p in sorted(ui_dir.rglob(ext)):
            files[rel_posix(p, REPO_ROOT)] = p.read_text(encoding="utf-8", errors="replace")
    for extra in (
        SOURCE_ROOT / "src/third_party/qhexedit2/chunks.cpp",
        SOURCE_ROOT / "src/third_party/qhexedit2/commands.cpp",
    ):
        if extra.exists():
            files[rel_posix(extra, REPO_ROOT)] = extra.read_text(encoding="utf-8", errors="replace")
    return files


def run_all(files: dict[str, str]) -> list[Finding]:
    all_findings: list[Finding] = []
    for _, fn in ALL_CHECKS:
        all_findings.extend(fn(files))
    return all_findings


def run_self_test() -> int:
    """Verify every rule catches its synthetic bad fixture and ignores its clean fixture."""
    cases: dict[str, tuple[dict[str, str], dict[str, str]]] = {
        "UI_DOUBLE_STYLESHEET": (
            {"Source/ui/shell/comparewindow_events.cpp": "void f() { setStyleSheet(qss); }"},
            {"Source/ui/shell/comparewindow_events.cpp": "void f() { applyTheme(); }"},
        ),
        "QAPP_FILTER_LATE_TYPE_CHECK": (
            {"Source/ui/shell/windowdroprouter.cpp": "bool WindowDropRouter::handleWidgetDragDropFilter(QObject* o, QEvent* event) { auto p = dropWorkflowPage(o); if (event->type() == QEvent::Drop) return true; return false; }"},
            {"Source/ui/shell/windowdroprouter.cpp": "bool WindowDropRouter::handleWidgetDragDropFilter(QObject* o, QEvent* event) { if (event->type() != QEvent::Drop) return false; auto p = dropWorkflowPage(o); return p != nullptr; }"},
        ),
        "UI_TO_PLAIN_TEXT_ISEMPTY": (
            {"Source/ui/text/foo.cpp": "bool f() { return edit->toPlainText().isEmpty(); }"},
            {"Source/ui/text/foo.cpp": "bool f() { return edit->document()->isEmpty(); }"},
        ),
        "UI_LARGE_VIEW_NON_VIRTUAL": (
            {"Source/ui/folder/foldermergepage.h": "class FolderMergePage { QTableWidget* table_; };"},
            {"Source/ui/folder/foldermergepage.h": "class FolderMergePage { QTableView* table_; };"},
        ),
        "UI_DATA_HOT_ALLOC_OR_IO": (
            {"Source/ui/table/m.cpp": "static bool helper(const QString& s) { QRegularExpression r(\"a\"); return r.match(s).hasMatch(); }\nQVariant M::data(const QModelIndex& i, int r) const { return helper(s); }"},
            {"Source/ui/table/m.cpp": "QVariant M::data(const QModelIndex& i, int r) const { return cached_[i.row()]; }"},
        ),
        "CHUNKS_PER_CALL_OPEN_CLOSE": (
            {"Source/src/third_party/qhexedit2/chunks.cpp": "QByteArray Chunks::data(qint64 p, qint64 s, QByteArray* h) const { if (!_ioDevice->open(QIODevice::ReadOnly)) return {}; return {}; }"},
            {"Source/src/third_party/qhexedit2/chunks.cpp": "QByteArray Chunks::data(qint64 p, qint64 s, QByteArray* h) const { return readCached(p, s); }"},
        ),
        "HEX_PER_BYTE_UNDO_CMD": (
            {"Source/src/third_party/qhexedit2/commands.cpp": "void UndoStack::overwrite(qint64 p, const QByteArray& b) { for (int i=0; i<b.size(); ++i) push(new CharCommand(chunks_, p+i)); }"},
            {"Source/src/third_party/qhexedit2/commands.cpp": "void UndoStack::overwrite(qint64 p, const QByteArray& b) { push(new BlockCommand(chunks_, p, b)); }"},
        ),
        "IMAGE_UNCACHED_CHECKERBOARD_LOOP": (
            {"Source/ui/image/canvas.cpp": "void draw() { for (int y=0; y<h; y+=8) { for (int x=0; x<w; x+=8) { p.fillRect(x,y,8,8,c); } } }"},
            {"Source/ui/image/canvas.cpp": "void draw() { p.fillRect(r, checkerBrush_); }"},
        ),
        "OVERVIEW_UNCACHED_PAINT_LOOP": (
            {"Source/ui/kit/diffoverviewwidget.cpp": "void DiffOverviewWidget::paintEvent(QPaintEvent*) { for (int i=0; i<differences_.size(); ++i) p.fillRect(0,i,4,2,c); }"},
            {"Source/ui/kit/diffoverviewwidget.cpp": "void DiffOverviewWidget::paintEvent(QPaintEvent*) { p.drawPixmap(0, 0, cache_); }"},
        ),
        "TEXT_DUPLICATE_ESC_SHORTCUT": (
            {"Source/ui/text/textcomparepage.cpp": "void f() { workflowux::installStandardShortcuts(this); }", "Source/ui/text/textfindbar.cpp": "void g() { new QShortcut(QKeySequence(Qt::Key_Escape), this); }"},
            {"Source/ui/text/textcomparepage.cpp": "void f() { workflowux::installStandardShortcuts(this); }", "Source/ui/text/textfindbar.cpp": "void g() { /* handled via page Esc chain */ }"},
        ),
        "WORKFLOW_WINDOW_SCOPE_SHORTCUT": (
            {"Source/ui/kit/pairedresultview.cpp": 'void f() { workflowux::bindCustomShortcut(previousButton_, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7)); }'},
            {"Source/ui/kit/pairedresultview.cpp": "void f() { prevAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut); }"},
        ),
        "SMOOTH_SCROLL_NO_SLIDER_CANCEL": (
            {"Source/ui/kit/smoothscroll.cpp": "class SmoothScrollAnimator { void step() {} };"},
            {"Source/ui/kit/smoothscroll.cpp": "class SmoothScrollAnimator { void init() { connect(bar_, &QScrollBar::sliderPressed, this, &SmoothScrollAnimator::stopAndSync); } };"},
        ),
        "PAIRED_VIEW_UNFIXED_ROW_HEIGHT": (
            {"Source/ui/kit/pairedresultview.cpp": "void configureTable(QTableView* t) { t->verticalHeader()->setDefaultSectionSize(26); }"},
            {"Source/ui/kit/pairedresultview.cpp": "void configureTable(QTableView* t) { t->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed); t->verticalHeader()->setDefaultSectionSize(26); }"},
        ),
        "UNBOUNDED_TREE_EXPAND_ALL": (
            {"Source/ui/text/structuredtreepanel.cpp": "void StructuredTreePanel::rebuildDiff(bool e) { if (e) treeView_->expandAll(); }"},
            {"Source/ui/text/structuredtreepanel.cpp": "void StructuredTreePanel::rebuildDiff(bool e) { if (e && nodeCount <= 2000) treeView_->expandAll(); }"},
        ),
        "SMOOTH_SCROLL_PER_ITEM_MISMATCH": (
            {"Source/ui/folder/foldermergepage.cpp": "void f() { auto* v = new QTableView(this); v->setVerticalScrollMode(QAbstractItemView::ScrollPerItem); smoothscroll::install(v); }"},
            {"Source/ui/folder/foldermergepage.cpp": "void f() { auto* v = new QTableView(this); v->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); smoothscroll::install(v); }"},
        ),
        "UI_FORBIDDEN_ENGINE_KNOB": (
            {"Source/ui/table/tablehelpers_ui.cpp": 'void f() { auto* l = new QLabel(text("排序内存 (MiB)")); }'},
            {"Source/ui/table/tablehelpers_ui.cpp": 'void f() { auto* l = new QLabel(text("按关键列自动排序对齐")); }'},
        ),
        "THEME_SWITCH_REENTRANT_OR_UNCACHED": (
            {"Source/ui/text/textcomparepage.cpp": "void TextComparePage::applyPreferences() { visualHighlighter_->rehighlightAll(); }"},
            {"Source/ui/text/textcomparepage.cpp": "void TextComparePage::applyPreferences() { visualHighlighter_->scheduleThemeRehighlight(); }"},
        ),
        "UNESCAPED_RICH_TOOLTIP": (
            {"Source/ui/folder/folderwidgets.cpp": "void f(const QString& tip) { QToolTip::showText(pos, tip, this); }"},
            {"Source/ui/kit/workflowux_helpers.cpp": "void f(const QString& tip) { QToolTip::showText(pos, escapePlainToolTip(tip), this); }"},
        ),
        "UNBOUNDED_VIEW_RESIZE_TO_CONTENTS": (
            {"Source/ui/folder/foldersyncpanel.cpp": "void f() { tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents); }"},
            {"Source/ui/folder/foldersyncpanel.cpp": "void f() { tree_->header()->setSectionResizeMode(0, QHeaderView::Interactive); }"},
        ),
        "UI_RAW_QPRINTER_CONSTRUCTION": (
            {"Source/tests/t2_ui/printbus_ui_tests/test_printbus.cpp": "void f() { QPrinter printer(QPrinter::ScreenResolution); }"},
            {"Source/tests/t2_ui/printbus_ui_tests/test_printbus.cpp": "void f() { auto printer = printbus::createPreviewPrinter(); }"},
        ),
        "WORKFLOWUX_DEAD_API": (
            {
                "Source/ui/kit/workflowux.h": "namespace workflowux { void unusedDeadHelper(QWidget* w); }",
                "Source/ui/text/textcomparepage.cpp": "void f() {}",
            },
            {
                "Source/ui/kit/workflowux.h": "namespace workflowux { void usedHelper(QWidget* w); }",
                "Source/ui/text/textcomparepage.cpp": "void f(QWidget* w) { workflowux::usedHelper(w); }",
            },
        ),
        "UI_BYPASS_SHELL_HEADER_OR_PROGRESS": (
            {"Source/ui/binary/binarywidgets.cpp": 'void f() { pathFrame->setObjectName(QStringLiteral("pathFrame")); c->progressBar->setMinimumHeight(22); }'},
            {"Source/ui/binary/binarywidgets.cpp": "void f() { auto* h = new workflowux::CompareShellHeader(cmd, paths, page); }"},
        ),
        "TEST_HARDCODED_QWAIT": (
            {"Source/tests/t2_ui/sample_test.cpp": "void t() { QTest::qWait(100); QThread::msleep(5); }"},
            {"Source/tests/t2_ui/sample_test.cpp": "void t() { QVERIFY(QTest::qWaitFor([]() { return true; }, 1000)); }"},
        ),
    }
    failed = 0
    for rule_id, fn in ALL_CHECKS:
        bad_files, good_files = cases[rule_id]
        bad_hits = fn(bad_files)
        good_hits = fn(good_files)
        if not bad_hits or good_hits:
            print(f"SELFTEST_FAIL {rule_id}: bad_hits={len(bad_hits)} good_hits={len(good_hits)}")
            failed += 1
    if failed:
        return 1
    print(f"PERF_HOTPATH_SELFTEST=PASS (rules={len(ALL_CHECKS)}/{len(ALL_CHECKS)})")
    return 0


def count_by_rule(findings: list[Finding]) -> dict[str, int]:
    counts = {rule_id: 0 for rule_id, _ in ALL_CHECKS}
    for f in findings:
        counts[f.rule] = counts.get(f.rule, 0) + 1
    return counts


RULE_INVENTORY_META: dict[str, tuple[str, str, str]] = {
    "UI_DOUBLE_STYLESHEET": ("ui/shell/comparewindow.cpp", "duplicate window-level setStyleSheet()", "single-layer cached qApp QSS via apptheme::applyThemeToApplication()"),
    "QAPP_FILTER_LATE_TYPE_CHECK": ("ui/shell/comparewindow_events.cpp", "dynamic_cast/parentWidget before event->type() check", "O(1) event->type() early-exit guard at top of filter"),
    "UI_TO_PLAIN_TEXT_ISEMPTY": ("ui/text/textmergepage_conflicts.cpp", "toPlainText().isEmpty() full-document copy", "O(1) document()->isEmpty() check"),
    "UI_LARGE_VIEW_NON_VIRTUAL": ("ui/folder/foldermergepage.cpp", "non-virtual QTableWidget/QTreeWidget in high-row-count views", "virtualized QTableView/QTreeView with QAbstractItemModel"),
    "UI_DATA_HOT_ALLOC_OR_IO": ("ui/folder/folderresultmodel.cpp", "QRegularExpression/QFileInfo/formatTimestampMs/toCaseFolded in data()", "zero-regex scan, baseNameOf, cached timestamps, entryIndex override map"),
    "CHUNKS_PER_CALL_OPEN_CLOSE": ("src/third_party/qhexedit2/chunks.cpp", "per-call open()/close() on every read", "persistent read-only handle + 256 KiB sliding page cache + releaseDevice()"),
    "HEX_PER_BYTE_UNDO_CMD": ("src/third_party/qhexedit2/commands.cpp", "per-byte CharCommand loop for block edits", "single BlockCommand via overwriteRange/insertRange/removeRange"),
    "IMAGE_UNCACHED_CHECKERBOARD_LOOP": ("ui/image/imageblendcanvas.cpp", "nested fillRect checkerboard loop per paintEvent", "cached 16x16 tiled checkerboard QBrush"),
    "OVERVIEW_UNCACHED_PAINT_LOOP": ("ui/kit/cachedoverviewlane.cpp", "uncached O(D) diff loop inside overview paintEvent()", "DPR-aware CachedOverviewLane offscreen QPixmap cache"),
    "TEXT_DUPLICATE_ESC_SHORTCUT": ("ui/text/textcomparepage.cpp", "duplicate active Key_Escape QShortcuts across page and find bar", "single unified Esc chain via workflowux::installStandardShortcuts()"),
    "WORKFLOW_WINDOW_SCOPE_SHORTCUT": ("ui/kit/pairedresultview.cpp", "window-scoped button/action shortcuts colliding in split view", "Qt::WidgetWithChildrenShortcut scoped QShortcut/QAction"),
    "SMOOTH_SCROLL_NO_SLIDER_CANCEL": ("ui/kit/smoothscroll.cpp", "SmoothScrollAnimator fights user scrollbar dragging", "stops animation immediately on sliderPressed/actionTriggered/external change"),
    "PAIRED_VIEW_UNFIXED_ROW_HEIGHT": ("ui/kit/pairedresultview.cpp", "unfixed vertical header height causing O(N) layout queries", "QHeaderView::Fixed row height on paired views"),
    "UNBOUNDED_TREE_EXPAND_ALL": ("ui/text/structuredtreepanel.cpp", "unbounded treeView_->expandAll() stalling large trees", "bounded auto-expand (<=2000 nodes) with expandDiffs fallback"),
    "SMOOTH_SCROLL_PER_ITEM_MISMATCH": ("ui/kit/pairedresultview.cpp", "ScrollPerItem or missing smoothscroll::linkPair() on smooth-scrolled item views", "ScrollPerPixel + fixed/uniform row height + smoothscroll::linkPair()"),
    "UI_FORBIDDEN_ENGINE_KNOB": ("ui/table/tablehelpers_ui.cpp", "low-level engine knobs (block MB, sort memory, lookahead, max diffs) exposed in UI", "100% auto-adapted in backend; UI keeps BC5 business rules only"),
    "THEME_SWITCH_REENTRANT_OR_UNCACHED": ("ui/kit/apptheme.cpp", "reentrant colorSchemeChanged, uncached QSS churn, or sync full-doc rehighlight on theme switch", "colorSchemeSyncGuard + same-lightness zero-QSS short-circuit + deferred theme rehighlight"),
    "UNESCAPED_RICH_TOOLTIP": ("ui/kit/workflowux_helpers.cpp", "QToolTip::showText() passed unescaped untrusted filenames/content", "centralized workflowux::showPlainToolTip() with HTML escaping"),
    "UNBOUNDED_VIEW_RESIZE_TO_CONTENTS": ("ui/folder/foldersyncpanel.cpp", "QHeaderView::ResizeToContents / resizeColumnsToContents() in unbounded data views", "Interactive/Fixed column widths sized from font metrics"),
    "UI_RAW_QPRINTER_CONSTRUCTION": ("ui/kit/printbus.cpp", "raw QPrinter construction triggering offline Windows Print Spooler stalls", "centralized printbus::createPreviewPrinter() selecting local software virtual printer"),
    "WORKFLOWUX_DEAD_API": ("ui/kit/workflowux.h", "zero-caller dead public utility in workflowux.h", "every public workflowux API has live callers outside workflowux*"),
    "UI_BYPASS_SHELL_HEADER_OR_PROGRESS": ("ui/binary/binarywidgets.cpp", "hand-written pathFrame, 22px progress height override, manual progressBar show/hide, or legacy rulesWidget_", "unified CompareShellHeader, ShellStatus 14px auto-visibility, and SessionRulesDialog"),
    "TEST_HARDCODED_QWAIT": ("tests/", "hardcoded QTest::qWait()/QThread::msleep()/sleep_for() sleeps in tests", "deterministic QTest::qWaitFor / QTRY_* / QSemaphore synchronization (0 remaining)"),
}


def write_ledger(path: pathlib.Path, findings: list[Finding]) -> None:
    counts = count_by_rule(findings)
    items = []
    for rule_id, _ in ALL_CHECKS:
        rel_file, old_desc, new_desc = RULE_INVENTORY_META[rule_id]
        if counts[rule_id] == 0:
            items.append({
                "id": f"perf_ux_{rule_id.lower()}",
                "file": rel_file,
                "status": "converted",
                "old": old_desc,
                "new": new_desc,
            })
        else:
            items.append({
                "id": f"perf_ux_{rule_id.lower()}",
                "file": rel_file,
                "status": "deferred",
                "delete_in": "v9.2.0-4",
                "reason": f"{counts[rule_id]} finding(s) remaining for {rule_id}",
            })
    payload = {
        "schema": "bfc.perf_ux_ledger.v1",
        "guard": "Perf_UX_Hotpaths_v7_10",
        "generated_at": datetime.datetime.now().isoformat(timespec="seconds"),
        "total_violations": len(findings),
        "items": items,
        "rules": {
            rule_id: {
                "batch": RULE_BATCH[rule_id],
                "baseline_count": counts[rule_id],
                "target_count": 0,
            }
            for rule_id, _ in ALL_CHECKS
        },
        "findings": [
            {"rule": f.rule, "path": f.path, "line": f.line, "detail": f.detail}
            for f in findings
        ],
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Static performance & UX hotpath auditor.")
    parser.add_argument("--self-test", action="store_true", help="Run built-in rule self-tests.")
    parser.add_argument("--compact", action="store_true", default=True, help="Compact low-token output (default).")
    parser.add_argument("--json", action="store_true", help="Output JSON findings.")
    parser.add_argument("--write-ledger", type=pathlib.Path, help="Write baseline ledger JSON.")
    parser.add_argument("--check-ledger", type=pathlib.Path, help="Check findings against ledger ratchet.")
    parser.add_argument("--strict-ratchet", action="store_true", help="Fail if counts dropped below ledger baseline.")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    t0 = time.perf_counter()
    files = load_source_files()
    findings = run_all(files)
    elapsed = time.perf_counter() - t0
    counts = count_by_rule(findings)

    if args.write_ledger:
        write_ledger(args.write_ledger, findings)
        print(f"PERF_LEDGER_WRITTEN={args.write_ledger.as_posix()} (rules={len(ALL_CHECKS)}, violations={len(findings)}, {elapsed:.2f}s)")
        return 0

    if args.json:
        print(json.dumps({
            "elapsed_s": round(elapsed, 3),
            "total_violations": len(findings),
            "counts": counts,
            "findings": [f.__dict__ for f in findings],
        }, indent=2, ensure_ascii=False))
        return 0 if not findings else 1

    if args.check_ledger:
        ledger = json.loads(args.check_ledger.read_text(encoding="utf-8"))
        regressions: list[str] = []
        improvements: list[str] = []
        cleared = 0
        for rule_id, _ in ALL_CHECKS:
            base = int(ledger["rules"][rule_id]["baseline_count"])
            cur = counts[rule_id]
            if cur == 0:
                cleared += 1
            if cur > base:
                regressions.append(f"{rule_id}: {cur} > baseline {base}")
            elif cur < base:
                improvements.append(f"{rule_id}: {base} -> {cur}")
        if regressions:
            print(f"PERF_HOTPATH_AUDIT=FAIL (regressions={len(regressions)}, total={len(findings)}, {elapsed:.2f}s)")
            for r in regressions:
                print(f"  REGRESSION | {r}")
            for f in findings:
                if any(f.rule == reg.split(":")[0] for reg in regressions):
                    print(f"  {f.rule} | {f.path}:{f.line} | {f.detail}")
            return 1
        if improvements and args.strict_ratchet:
            print(f"PERF_HOTPATH_AUDIT=UNDERSHOT (improved={len(improvements)}, run --write-ledger to tighten)")
            for imp in improvements:
                print(f"  IMPROVED | {imp}")
            return 2
        status = "PASS_ZERO" if len(findings) == 0 else "PASS_BASELINE"
        print(
            f"PERF_HOTPATH_AUDIT={status} "
            f"(rules={len(ALL_CHECKS)}, cleared={cleared}/{len(ALL_CHECKS)}, "
            f"violations={len(findings)}, {elapsed:.2f}s)"
        )
        for imp in improvements:
            print(f"  IMPROVED | {imp} (run --write-ledger to lock lower)")
        return 0

    if not findings:
        print(f"PERF_HOTPATH_AUDIT=PASS (rules={len(ALL_CHECKS)}/{len(ALL_CHECKS)}, violations=0, {elapsed:.2f}s)")
        return 0

    print(f"PERF_HOTPATH_AUDIT=FINDINGS (rules={len(ALL_CHECKS)}, violations={len(findings)}, {elapsed:.2f}s)")
    for f in findings:
        print(f"  {f.rule} | {f.path}:{f.line} | {f.detail}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
