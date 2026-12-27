# 贡献指南（Contributing to Compare 对比大师）

欢迎为 **Compare 对比大师** 提交 Issue、Bug 修复或功能改进！本项目采用 **GNU General Public License v3.0 (GPLv3)** 开源协议，第三方依赖许可见 [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md)。

## 1. 开发环境要求（Windows x64）

- **操作系统**：Windows 10 / 11 x64
- **编译器**：Visual Studio 2022（MSVC x64 C++20）
- **Qt**：Qt 6.8.3 (`msvc2022_64`，纯 Qt Widgets 栈：Core / Gui / Widgets / Network / Svg / PrintSupport / Core5Compat / Test，零 QtQuick/QML 依赖)
- **构建工具**：CMake 3.25+、Ninja、PowerShell 7 (`pwsh`)
- **安装包（可选）**：Inno Setup 6（仅正式打包阶段需要）

## 2. 本地构建与测试

在仓库根目录使用 PowerShell 7 (`pwsh`) 执行分阶段脚本：

```powershell
# 1. 开发期最快闭环：按构建图最小影响面自动增量编测（推荐）
pwsh -NoProfile -File Source\tools\dev.ps1 -Affected -Compact

# 2. 增量静态检查（版本号、BOM、热路径反模式、门禁防误改）
pwsh -NoProfile -File Source\tools\lint_diff.ps1

# 3. 完整机械架构门禁与离线测试（与 CI 对齐）
pwsh -NoProfile -File Source\tools\gate.ps1 -Mode Full -OffscreenTests

# 4. 正式清洁构建与测试（L2 发版阶段分进程调用）
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Toolchain
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Configure
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Build
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Test
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Test -TestRegex "test_textcomparer"
```

## 3. 代码与提交规范

1. **安全与内存边界**：
   - 严禁破坏二进制比较 >100 GB 有界流式读取的内存边界。
   - 所有文件写盘必须经由 `AtomicDocumentWriter` 先写临时文件再原子提交，并校验外部修改与保留原编码。
   - 后台异步任务统一使用 `AsyncTaskHost`（全库通过 CMake 架构守卫禁止手写裸 `QThread` 子类）；实现 `.cpp ≤ 1,050` 行（`900–950` 行提前按职责拆）、`.h ≤ 300` 行、单类 `≤ 2,500` 行、0 处裸 `delete`（完整红线见 [AGENTS.md](AGENTS.md)）。
   - 64 位偏移、行号乘积与滚动条比例统一使用 `qint64`/`quint64`。
2. **用户向简体中文界面**：
   - 面向用户的提示、错误与命令行输出保持自然简洁的简体中文，避免暴露内部研发术语。
3. **回归测试**：
   - 修复每个 Bug 须附带能稳定复现该问题的自动回归测试，并确保受影响模块的 CTest 全部通过。
4. **保持 100% 自研与合规**：
   - 所有提交代码与资源须为原创或明确兼容 GPLv3 的开源依赖，并在 [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md) 中如实声明。

## 4. 提交 Pull Request

- 请基于 `main` 分支创建特性/修复分支，提交信息清晰说明改动原因与范围。
- 提交 PR 前请确认本地 `lint_diff.ps1`、`check_refactor_ledger.ps1 -Mode All` 与 `gate.ps1 -Mode Full -OffscreenTests` 全部通过，且未将 `_build`、`_install` 或临时文件纳入 Git。
