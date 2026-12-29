# Contributing to Compare

[English](#english) · [简体中文](#简体中文)

---

## English

Thank you for your interest in contributing to **Compare**! Compare is licensed under **GNU General Public License v3.0 (GPLv3)**. All third-party static dependencies and licenses are listed in [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md).

### Scope Boundary

Compare is strictly focused on **local Windows 10/11 x64** file, folder, text, table, binary, image, archive, PE, media, and read-only registry comparison, 3-way merge, and sync. Remote protocols (FTP/SFTP/WebDAV/cloud storage/VFS/VCS hosting) are intentionally out of scope to keep the native C++20/Qt 6 binary fast, auditable, and lightweight.

### Prerequisites (Windows x64)

- **OS**: Windows 10 / 11 (x64)
- **Compiler**: Visual Studio 2022 (`MSVC v143`, C++20)
- **Qt**: Qt 6.8.x (`msvc2022_64`, pure Qt Widgets stack — Core, Gui, Widgets, Network, Svg, PrintSupport, Core5Compat, Test; zero QtQuick/QML)
- **Tools**: CMake 3.25+, Ninja, PowerShell 7 (`pwsh`), Python 3.10+
- **Installer (optional)**: Inno Setup 6 (`ISCC.exe`) for building the Windows installer

### Local Build & Verification

Run all project scripts from the repository root with **PowerShell 7 (`pwsh`)**:

```powershell
# 1. Fastest edit-compile-test loop (builds & tests only affected targets)
pwsh -NoProfile -File Source\tools\dev.ps1 -Affected -Compact

# 2. Fast static checks (version sync, UTF-8 BOM, hot-path audit, dead links)
pwsh -NoProfile -File Source\tools\lint_diff.ps1

# 3. Bilingual i18n zero-leak check (0 unwrapped CJK, 0 missing/unfinished strings)
python Source\tools\sync_i18n.py --check

# 4. Full architectural refactor ledger & CI-equivalent gate
pwsh -NoProfile -File Source\tools\check_refactor_ledger.ps1 -Mode All
pwsh -NoProfile -File Source\tools\gate.ps1 -Mode Full -OffscreenTests
```

### Engineering Rules (Summary of [AGENTS.md](AGENTS.md))

1. **Protected Gate Files**: Never modify `Source/cmake/legacy_guards.cmake`, `Source/cmake/guard_selftest/*`, `Source/tools/gate.ps1`, or `.github/workflows/ci.yml` without explicit maintainer authorization.
2. **Code Size & Safety Limits**:
   - Production `.cpp` ≤ 1,050 lines (split cleanly by cohesion around 900–950 lines), `.h` ≤ 300 lines, class aggregate ≤ 2,500 lines, zero raw `delete`.
   - Register every new header in `Source/CMakeLists.txt` `SOURCES`.
   - Use `AsyncTaskHost` for background work (no raw `QThread` subclasses), `AtomicDocumentWriter` for all file writes, and 64-bit `qint64`/`quint64` for offsets and counts.
3. **Bilingual i18n**: Wrap all user-facing strings with `i18n::tr(...)`, update `Source/translations/compare_en_US.ts`, and verify `python Source/tools/sync_i18n.py --check` passes with `0` leaks.
4. **Regression Tests**: Every bug fix or feature must include automated CTest coverage that fails when the fix is reverted.
5. **License Hygiene**: Third-party code must be GPLv3-compatible (MIT/BSD/Apache-2.0/Zlib/MPL/Public Domain/LGPL), statically compiled from source under `Source/src/third_party/`, and documented in [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md).

### Submitting a Pull Request

- Branch from `main` with clear, focused commits.
- Ensure `lint_diff.ps1`, `sync_i18n.py --check`, `check_refactor_ledger.ps1 -Mode All`, and `gate.ps1 -Mode Full -OffscreenTests` all pass before opening the PR.
- Do not commit `_build/`, `_install/`, `_real_samples/`, or `Final_Releases/`.

---

## 简体中文

欢迎为 **Compare 对比大师** 提交 Issue、Bug 修复或功能改进！本项目采用 **GNU General Public License v3.0 (GPLv3)** 开源协议，第三方依赖许可见 [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md)。

### 1. 开发环境要求（Windows x64）

- **操作系统**：Windows 10 / 11 x64
- **编译器**：Visual Studio 2022（MSVC x64 C++20）
- **Qt**：Qt 6.8.x（`msvc2022_64`，纯 Qt Widgets 栈，零 QtQuick/QML 依赖）
- **构建与检查工具**：CMake 3.25+、Ninja、PowerShell 7（`pwsh`）、Python 3.10+
- **安装包（可选）**：Inno Setup 6（仅正式打包安装程序时需要）

### 2. 本地构建与门禁检查

在仓库根目录使用 PowerShell 7（`pwsh`）执行：

```powershell
# 1. 开发期最小影响面增量编测（最快闭环）
pwsh -NoProfile -File Source\tools\dev.ps1 -Affected -Compact

# 2. 增量静态检查（版本号、BOM、热路径反模式、Markdown 死链、门禁防误改）
pwsh -NoProfile -File Source\tools\lint_diff.ps1

# 3. 中英双语零漏译门禁
python Source\tools\sync_i18n.py --check

# 4. 完整机械架构账单与离屏门禁（与 CI 对齐）
pwsh -NoProfile -File Source\tools\check_refactor_ledger.ps1 -Mode All
pwsh -NoProfile -File Source\tools\gate.ps1 -Mode Full -OffscreenTests
```

### 3. 代码与提交规范

- 严格遵守 [AGENTS.md](AGENTS.md) 全部工程红线：实现 `.cpp ≤ 1,050` 行（`900–950` 行提前按职责拆分）、`.h ≤ 300` 行、单类 `≤ 2,500` 行、`0` 处裸 `delete`、写盘统一走 `AtomicDocumentWriter`、异步统一走 `AsyncTaskHost`、64 位偏移/行号统一使用 `qint64`/`quint64`。
- 所有用户可见文案须经 `i18n::tr()` 收口并同步补齐 `Source/translations/compare_en_US.ts` 英文翻译，保持自然人话，通过 `sync_i18n.py --check`。
- 每个 Bug 修复与新功能须附带自动化回归单测，确保 `gate.ps1 -Mode Full -OffscreenTests` 全绿后再提交 PR。
