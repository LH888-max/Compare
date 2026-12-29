# Security Policy

> **中文摘要**：Compare 对比大师是 100% 纯本地离线桌面工具，零后台联网与遥测。如发现安全漏洞（例如解析器崩溃、归档路径穿越、内存越界或命令注入），请通过 GitHub Security Advisories 私密报告，切勿公开提交含 PoC 的 Issue。

## Supported Versions

Only the latest stable release receives security fixes:

| Version | Supported |
| --- | --- |
| `v9.x` (latest) | Yes |
| `< v9.0.0` | No — please upgrade to the latest release |

## Reporting a Vulnerability

If you discover a security vulnerability in **Compare**, please report it privately so we can investigate and ship a fix before public disclosure:

1. **Preferred**: Open a private report via [GitHub Security Advisories](https://github.com/LH888-max/Compare/security/advisories/new).
2. **Information to include**:
   - Compare version (`Compare --version`) and Windows version/architecture.
   - Affected workflow or component (e.g., Archive, XLSX/XLS, Text/PDF extraction, External Converter, Shell Extension, Installer).
   - Minimal reproduction steps or sanitized test sample (do **not** attach private credentials or sensitive data).
   - Expected vs. actual behavior (crash address, exception code, or security boundary violated).

We aim to acknowledge reports within **3 business days** and provide a remediation plan or patch once verified.

## Security Architecture & Boundaries

Compare is designed around strict local-first defense-in-depth:

- **100% Offline & Zero Telemetry**: All file reading, comparison, 3-way merging, synchronization, report export, and offline Help Center browsing run strictly locally. Compare makes **zero background network requests** and never uploads files, paths, clipboard contents, or archive passwords.
- **Hardened Native Windows Binaries**: Official releases are compiled with MSVC x64 `/guard:cf` (Control Flow Guard), `/CETCOMPAT` (Intel CET Shadow Stack compatibility), `/Brepro` (reproducible builds), and `/ffile-prefix-map` (zero local build path leaks), verified automatically by `Source/tools/audit_install.ps1`.
- **Safe File Writes (`AtomicDocumentWriter`)**: Edits, merges, and patches write to temporary files with external-modification snapshot verification before atomic replacement, preserving original encoding and line endings.
- **Parser & Archive Defenses**:
  - Archive extraction enforces canonical path checks against ZipSlip / path traversal and rejects symlinks/junction escapes.
  - XLSX/ODS/DOCX/XLS readers enforce bounded 64 KiB streaming decompression limits and cell/package ceilings to mitigate ZIP bombs and malformed-header OOMs.
  - External converters pass file paths via `COMPARE_INPUT_FILE` / `COMPARE_OUTPUT_FILE` environment variables rather than shell string interpolation; converters imported from `.bfcconfig` are disabled by default until explicitly reviewed and enabled by the user.
  - Registry Compare operates strictly read-only (`KEY_READ`) and never modifies live Windows Registry keys.
- **Supply Chain Integrity**: Every GitHub Release includes `SHA256SUMS.txt` covering both the installer (`Compare_<ver>_Setup_x64.exe`) and the portable package (`Compare_<ver>_Portable_x64.zip`). Always verify checksums before running downloaded binaries.
