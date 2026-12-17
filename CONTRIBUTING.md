# 贡献指南（Contributing to Compare 对比大师）

欢迎为 **Compare 对比大师** 提交 Issue、Bug 修复或功能改进！本项目采用 **GNU General Public License v3.0 (GPLv3)** 开源协议，第三方依赖许可见 [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md)。

## 1. 开发环境要求（Windows x64）

- **操作系统**：Windows 10 / 11 x64
- **编译器**：Visual Studio 2022（MSVC x64 C++20）
- **Qt**：Qt 6.8.3 (`msvc2022_64`，含 Core / Gui / Widgets / Quick / QuickWidgets / Svg / PrintSupport / Core5Compat / Test)
- **构建工具**：CMake 3.25+、Ninja、PowerShell 7 (`pwsh`)
- **安装包（可选）**：Inno Setup 6（仅正式打包阶段需要）

## 2. 本地构建与测试

在仓库根目录使用 PowerShell 7 (`pwsh`) 执行分阶段脚本：

```powershell
# 1. 工具链检查
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Toolchain

# 2. 配置（首次或清理 _build/_install 后）
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Configure

# 3. Release 构建（增量构建可重复运行）
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Build

# 4. 运行 CTest 自动化测试（支持 -TestRegex 过滤单模块）
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Test
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase Test -TestRegex "test_textcomparer"

# 5. QML 静态检查
pwsh -NoProfile -File Source\tools\build_release.ps1 -Phase QmlLint

# 6. 完整机械架构门禁与离线测试（与 CI 对齐）
pwsh -NoProfile -File Source\tools\gate.ps1 -Mode Full -OffscreenTests
```

## 3. 代码与提交规范

1. **安全与内存边界**：
   - 严禁破坏二进制比较 >100 GB 有界流式读取的内存边界。
   - 所有文件写盘必须经由 `AtomicDocumentWriter` 先写临时文件再原子提交，并校验外部修改与保留原编码。
   - 后台异步任务统一使用 `AsyncTaskHost`（全库通过 CMake 架构守卫禁止手写裸 `QThread` 子类）；单生产文件控制在 `≤ 800` 行以内。
   - 64 位偏移、行号乘积与滚动条比例统一使用 `qint64`/`quint64`。
2. **用户向简体中文界面**：
   - 面向用户的提示、错误与命令行输出保持自然简洁的简体中文，避免暴露内部研发术语。
3. **回归测试**：
   - 修复每个 Bug 须附带能稳定复现该问题的自动回归测试，并确保受影响模块的 CTest 全部通过。
4. **保持 100% 自研与合规**：
   - 所有提交代码与资源须为原创或明确兼容 GPLv3 的开源依赖，并在 [Source/THIRD_PARTY_NOTICES.md](Source/THIRD_PARTY_NOTICES.md) 中如实声明。

## 4. 提交 Pull Request

- 请基于 `main` 分支创建特性/修复分支，提交信息清晰说明改动原因与范围。
- 提交 PR 前请确认本地 `Build`、`Test` 与 `QmlLint` 全部通过，且未将 `_build`、`_install` 或临时文件纳入 Git。
