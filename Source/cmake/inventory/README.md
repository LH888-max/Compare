# 架构整改盘点与债务去向清单（AGENTS.md §5.1–§5.3）

本目录存放所有受 `Source/cmake/legacy_guards.cmake` 与 `Source/tools/gate.ps1` 校验的结构化盘点清单（JSON）。

## 字段约束（由 `gate.ps1` 机械校验）

每个 `*.json` 文件包含 `batch`、`guard`、`items` 数组；数组内每条记录必须满足：
- `id`（非空唯一字符串）
- `file`（相对于 `Source/` 的文件路径，且文件必须真实存在）
- `status`：仅允许 `"converted"`、`"deferred"`、`"orchestration"`
  - `status == "converted"`：必须提供非空 `old`（旧写法）与 `new`（新接口真实调用）
  - `status == "deferred"`：必须提供非空 `delete_in`（合法里程碑批次，如 `v6.2.0-1`）与 `reason`
  - `status == "orchestration"`：仅限 `bfc_shell` 跨工作流合法编排，必须提供非空 `reason`
