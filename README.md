<div align="center">

# Compare

**Fast, native Windows 10/11 (x64) local file, folder, text, table, binary, image, archive, PE, media, and registry comparison, 3-way merge, and synchronization.**

**English** | [简体中文](README.zh-CN.md)

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Platform: Windows 10/11 x64](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0078D6.svg)](#installation)
[![Built with C++20 & Qt 6](https://img.shields.io/badge/Built%20with-C%2B%2B20%20%2B%20Qt%206%20Widgets-41CD52.svg)](#building-from-source)
[![Offline & Zero Telemetry](https://img.shields.io/badge/Privacy-100%25%20Offline%20%C2%B7%20Zero%20Telemetry-16A34A.svg)](SECURITY.md)

![Compare Light and Dark Theme Text Compare](docs/screenshots/hero-light-dark.png)

*150% DPI native Apple Light & Dark UI · Pure Qt Widgets (zero QML/QtQuick/D3D bloat · ~45 MiB portable · ~16 MiB installer)*

</div>

---

## Why Compare?

**Compare** is a 100% local, open-source (GPLv3) Windows desktop comparison, 3-way merge, and folder synchronization tool engineered in **C++20 + static C libraries + Qt 6 Widgets**. It pairs a familiar, zero-configuration **Beyond Compare 5–style workflow** with modern native performance, bounded-memory streaming engines, and an Apple-inspired Light/Dark interface:

- **Zero Telemetry & 100% Offline**: No accounts, no license servers, no analytics, no background network calls — every comparison, merge, sync, and offline `F1` Help Center lookup runs strictly on your machine.
- **Extreme Scale Without Memory Meltdowns**:
  - **>100 GB Streaming Binary/Hex Diff & Edit**: 64-bit offsets, bounded page cache (~258 MiB peak RAM on 4 GB non-sparse files at ~908 MiB/s), virtual-gap byte insert/delete alignment, wildcard hex search (`DE ?? A? ?F`), and streaming `.bfcpatch` patches.
  - **>64 MiB Paged Virtual Text Diff & Streaming Writeback**: `QGlyphRun`-batched virtual dual-pane canvas with piece-table chunk adoption (`PagedTextPatch`), 256-step undo/redo, and zero-reencoding streaming atomic saves preserving original BOM, encoding, and line endings.
  - **500k-Row Spreadsheet Table Diff**: Compact UTF-8 `TableTextArena` (~97 MiB for 500k × 6 CSV at `0.065 ms/frame`), 512 columns, visual column rules (key/ignore/unimportant/type/tolerance), orphan-row cross-side insert/delete, lossless CSV/TSV, and format-preserving multi-sheet `.xlsx` writeback (plus read-only `.xls`, `.ods`, `.html`, `.jsonl`, `.sqlite`).
  - **Tree-Level 3-Way Structured Semantic Merge**: Key-order-independent, formatting-immune 3-way merge for **JSON, YAML (including multi-document `---`), XML, TOML, and INI**, alongside Myers/Patience line merge with colored source-origin gutters and `git mergetool` support.
  - **Native Win32 Parallel Folder Compare & Sync**: `FindFirstFileExW` multi-threaded enumeration (50k files/side in `0.32s`, 173k Linux kernel tree in `3.54s`), Flatten view, Align With, Compare Selected Contents, full-action interactive Folder Sync preview, and single-pass 3-way Folder Merge.
- **Professional Windows Ecosystem**:
  - **`Compare.com` Console Forwarder**: Type `compare` directly in PowerShell, CMD, or Git Bash — synchronous stdout/stderr, `Ctrl+C`, and exit codes (`0`/`1`/`2`/`3`) in CLI mode; instant non-blocking launch in GUI mode (`--wait` / `--merge` block for Git/SVN).
  - **Full Bilingual (`English` / `简体中文`)** across GUI, CLI, `Compare.com`, Explorer shell extension, HTML reports, Inno Setup installer, and an embedded **4-volume · 22-topic offline `F1` Help Center**.
  - **True Zero-Registry Portable Mode**: Place `portable.flag` next to `Compare.exe` (included in the Portable ZIP) to keep `Compare.ini` and `data/` completely self-contained.

---

## Visual Tour

<table>
  <tr>
    <td width="50%">
      <img src="docs/screenshots/folder-compare.png" alt="Folder Compare & Sync" />
      <p align="center"><b>Folder Compare &amp; Sync</b> — BC5 central status spine, rules, Flatten, Align With &amp; interactive Sync preview</p>
    </td>
    <td width="50%">
      <img src="docs/screenshots/text-merge.png" alt="3-Way Text Merge" />
      <p align="center"><b>3-Way Text Merge</b> — Myers/Patience + tree-level structured merge, colored source-origin gutters &amp; diff/conflict navigation</p>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="docs/screenshots/table-compare.png" alt="Spreadsheet Table Compare" />
      <p align="center"><b>Table Compare</b> — 512-column grid, visual key/tolerance column rules, orphan-row merge &amp; in-place <code>.xlsx</code> writeback</p>
    </td>
    <td width="50%">
      <img src="docs/screenshots/binary-hex.png" alt="Binary / Hex Compare" />
      <p align="center"><b>Binary / Hex Compare</b> — 64-bit streaming diff/edit, virtual-gap alignment, wildcard mask search &amp; inspector bar</p>
    </td>
  </tr>
  <tr>
    <td colspan="2">
      <img src="docs/screenshots/image-compare.png" alt="Image Compare" />
      <p align="center"><b>Image Compare</b> — Multi-scale auto-align, perceptual CIE76 &amp; per-channel R/G/B/A diff, Split Slider, Flicker, EXIF/ICC &amp; 324 MP streaming WIC support</p>
    </td>
  </tr>
</table>

---

## Feature Comparison

An objective comparison with popular desktop diff & merge tools (based on current public capabilities):

| Capability | **Compare (v9.0.0)** | Beyond Compare 5 | WinMerge | Meld | KDiff3 |
| --- | :---: | :---: | :---: | :---: | :---: |
| **License / Cost** | **GPLv3 (Free & Open Source)** | Commercial | GPLv2 (Free) | GPLv2 (Free) | GPLv2 (Free) |
| **Platform** | Windows 10/11 x64 | Win / macOS / Linux | Windows | Linux / Win / macOS | Win / macOS / Linux |
| **Remote (FTP/SFTP/Cloud/VCS)** | No *(local-only by design)* | Yes | No | Local VCS UI | No |
| **Folder Compare, Sync & 3-Way Merge** | Yes (50k files/side in 0.32s) | Yes | Compare + 3-Way | Compare | Compare + 3-Way |
| **Text Diff & 3-Way Merge** | Yes (+ `>64 MiB` paged edit) | Yes | Yes | Yes | Yes |
| **Tree-Level Structured Merge (JSON/YAML/XML/TOML/INI)** | **Yes (built-in)** | No *(text rules)* | No | No | No |
| **Spreadsheet Table Diff (CSV/XLSX/XLS/ODS/SQLite)** | **Yes (500k-row Arena + `.xlsx` writeback)** | Yes (CSV/Excel) | CSV/TSV | No | No |
| **>100 GB Streaming Binary / Hex Edit** | **Yes (bounded RAM + `.bfcpatch`)** | Yes | Basic binary | No | No |
| **Image Diff (Perceptual / Per-Channel / 324 MP)** | **Yes (WIC streaming + EXIF/ICC)** | Yes | Yes | No | No |
| **Archives (ZIP/AES/TAR/7z/RAR/ZSTD/LZ4)** | **Yes (writable ZIP/TAR + CNG AES)** | Yes | Via 7-Zip plugin | No | No |
| **PE/Version, Media Cover Art & Read-Only Registry** | **Yes (all 3 built-in)** | Version + Registry | No | No | No |
| **Console CLI Forwarder (`Compare.com`) & `@script.txt`** | **Yes** | Yes (`BComp.com`) | CLI | CLI | CLI |
| **Win11 Top-Level Context Menu (Sparse MSIX)** | **Yes (1-click in Settings)** | Yes | Yes | No | No |
| **Bilingual EN/ZH + Offline `F1` Help Center** | **Yes (4 vols · 22 topics)** | Yes | Yes | Yes | Yes |

---

## All 11 Local Workflows

| Workflow | Highlights |
| --- | --- |
| **Folder Compare** | Native Win32 parallel scan, 500k-file cache, BC5 status spine, Flatten, Align With, Compare Selected Contents, PE version / NTFS attribute / symlink diff, advanced size/date/attribute filters, `.bfcsnap` snapshots, in-place archive expansion, cascade HTML & `.patch` reports |
| **Folder Sync & 3-Way Folder Merge** | Interactive full-action preview with per-item checkbox overrides, versioned backup before overwrite, single-pass 3-way folder merge, double-click conflict to launch 3-way Text Merge with save-back |
| **Text Compare** | Dual-pane minimap, 20px clickable metadata chips, viewport-clipped diff bridges, 14-language syntax & comment-aware rules, 10 built-in unimportant-text presets, Unsorted line alignment, Unified Diff `.patch` export/apply, extended encodings (UTF-8/16/32, GB18030, Shift-JIS, Big5, EUC-KR, ISO-8859-1, lossless Windows-1252), read-only `.docx`/`.pptx`/`.odt`/`.rtf`/PDF extraction, `>64 MiB` paged virtual editing |
| **3-Way Text Merge** | Myers / Patience + `zdiff3` smart resolution, tree-level structured semantic merge (JSON/YAML/XML/TOML/INI), colored source-origin output gutters, separate **Next/Prev Diff** vs **Next/Prev Conflict** navigation, unimportant & replacement rules, full `Ctrl+Z` undo |
| **Table Compare** | 512-column virtual grid (`TableTextArena`), visual Column Rules panel (key/ignore/unimportant/mapping/type/tolerance), orphan-row cross-side insert/delete, keyless unsorted alignment, lossless CSV/TSV & in-place multi-sheet `.xlsx` writeback, read-only `.xls` (`libxls`), `.ods`, `.html`, `.jsonl`, `.sqlite` |
| **Binary / Hex Compare** | 64-bit offsets, >100 GB bounded streaming diff/edit, virtual-gap alignment, wildcard masked hex search (`DE ?? A? ?F`), `Alt+Left`/`Alt+Right` offset history, streaming `.bfcpatch` export/apply, `HexInspectorBar` |
| **Image Compare** | Multi-scale auto-align, EXIF & ICC diff panel, per-side rotation/flip, Split Slider, Onion Skin, Flicker, per-channel R/G/B/A & perceptual CIE76 tolerance, 324 MP WIC streaming |
| **Archive Compare** | Pure static `libarchive` (`ZIP/ZIP64`, `TAR/GZ/BZ2/XZ/ZST`, `ZSTD`, `LZ4`, `7z`, `RAR`), Windows CNG encrypted ZIP (ZipCrypto & WinZip AES-128/256) read-only decrypt & extract, atomic writable ZIP/TAR/TAR.GZ with ZipSlip protection |
| **PE / Version Compare** | PE headers, version resources, imports, deep export table (ordinals/forwarders/SHA-256), offline read-only Authenticode certificate details |
| **Media Tag Compare** | Static `TagLib` metadata diff for MP3 (with Xing/VBRI VBR parsing), FLAC, MP4, OGG, Opus, WAV, plus side-by-side embedded cover-art diff |
| **Registry Compare** | `.reg` file diff with multiline `REG_SZ` safety + strictly read-only (`KEY_READ`) live Windows Registry snapshot diff (`reg://`) and `.reg` patch export |

---

## Installation

Download the latest release from [**GitHub Releases**](https://github.com/LH888-max/Compare/releases/latest):

### 1. Windows Installer (Recommended)
Run **`Compare_<version>_Setup_x64.exe`**:
- Full **English & Simplified Chinese** installation and uninstallation wizard.
- Installs per-user by default (no admin / UAC required; all-users install also supported).
- Optional tasks: **Add to user `PATH`** (`Compare` / `Compare.com` ready in any terminal), **Windows Explorer context menu**, **`.bfcsession`/`.bfcworkspace` file associations**, and **`App Paths`** (`Win+R` → `compare`).
- Automatic safe upgrade detection and clean silent uninstall (`/VERYSILENT /SUPPRESSMSGBOXES /NORESTART`).

### 2. Portable ZIP (Zero Registry)
Extract **`Compare_<version>_Portable_x64.zip`** anywhere (USB drive, local tools folder) and launch `Compare.exe` or `Compare.com`:
- Ships with **`portable.flag`** next to `Compare.exe` — all settings (`Compare.ini`) and sessions (`data/`) stay inside the folder with **zero Windows Registry writes**.
- Delete `portable.flag` if you prefer storing settings in the current user Registry.

### 3. Package Manager Manifests (Winget & Scoop)
Official manifest templates are maintained in-repo:
- **Winget**: [Source/packaging/winget/](Source/packaging/winget/LiHao.Compare.yaml) (`LiHao.Compare`)
- **Scoop**: [Source/packaging/scoop/compare.json](Source/packaging/scoop/compare.json) (exposes `compare` shim via `Compare.com` and persists `portable.flag`, `Compare.ini`, and `data/`)

### Windows SmartScreen & SHA-256 Verification
Because **Compare** is an independent open-source project without a paid EV code-signing certificate, Windows Defender SmartScreen may show *"Windows protected your PC"* on new releases. Every official release publishes **`SHA256SUMS.txt`** built directly by GitHub Actions (`.github/workflows/release.yml`). Verify your download in PowerShell before running:

```powershell
Get-FileHash .\Compare_v9.0.0_Setup_x64.exe -Algorithm SHA256
# Compare the hash against SHA256SUMS.txt on the GitHub Release page
```

If SmartScreen prompts after checksum verification, click **More info → Run anyway** (or build directly from source below).

---

## CLI, Git & VS Code Integration

Thanks to **`Compare.com`** (Win32 console forwarder prioritized by Windows `PATHEXT`), running `compare` in PowerShell, CMD, or Git Bash behaves like a native CLI tool while GUI launches detach immediately:

```powershell
# Version & help
compare --version
compare --help

# Auto-detect & open GUI comparison (returns immediately)
compare left.py right.py
compare dir_v1 dir_v2

# Headless CLI diff (exit codes: 0 = identical, 1 = differences, 2 = error, 3 = canceled)
compare --text-compare a.cpp b.cpp --report-html diff.html
compare --folder-compare dir_a dir_b --compare-rules --report-json result.json

# Batch automation script
compare @sync_script.txt

# 3-way merge (blocks until saved & closed)
compare --merge --wait left.py right.py base.py --merge-output merged.py
```

### Git `difftool` & `mergetool`
Configure in one click from **Settings → Tool Integration**, or add to `~/.gitconfig`:

```ini
[diff]
    tool = compare
[difftool "compare"]
    cmd = "\"Compare.com\" --new-window \"$LOCAL\" \"$REMOTE\""
[merge]
    tool = compare
[mergetool "compare"]
    cmd = "\"Compare.com\" --merge --wait \"$LOCAL\" \"$REMOTE\" \"$BASE\" --merge-output \"$MERGED\""
    trustExitCode = true
```

---

## Building from Source

### Requirements
- **Windows 10 / 11 x64**
- **Visual Studio 2022** (`MSVC v143` C++20 x64 toolset)
- **Qt 6.8.x** (`msvc2022_64` — Core, Gui, Widgets, Network, Svg, PrintSupport, Core5Compat, Test)
- **CMake 3.25+**, **Ninja**, **PowerShell 7 (`pwsh`)**, **Python 3.10+**

### Build & Test Commands

```powershell
# Incremental affected build & tests
pwsh -NoProfile -File Source\tools\dev.ps1 -Affected -Compact

# Full CI-equivalent gate (guards + inventory + build + offscreen CTest)
pwsh -NoProfile -File Source\tools\gate.ps1 -Mode Full -OffscreenTests

# Bilingual i18n static zero-leak check
python Source\tools\sync_i18n.py --check
```

See [CONTRIBUTING.md](CONTRIBUTING.md) and [Source/README.md](Source/README.md) for architecture details and contribution guidelines.

---

## Safety, Privacy & Documentation

- **Safety First**: Deletes confirm and move to Recycle Bin; all saves go through `AtomicDocumentWriter` with external-change verification and original encoding preservation; archive extraction blocks ZipSlip and symlink escapes; Registry Compare is strictly read-only (`KEY_READ`).
- **Performance Benchmarks**: Verified on real multi-GB datasets — see [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md).
- **Documentation**:
  - [Full Changelog](CHANGELOG.md) · [Roadmap](ITERATION_PLAN.md)
  - [Security Policy](SECURITY.md) · [Contributing Guide](CONTRIBUTING.md)
  - [Third-Party Open-Source Notices](Source/THIRD_PARTY_NOTICES.md) · [GPLv3 License](LICENSE)
  - Built-in **Offline `F1` Help Center** (4 volumes · 22 topics · English & Simplified Chinese)
