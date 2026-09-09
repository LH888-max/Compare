# 开源项目调研记录

本项目既调研开源项目，也在许可证允许的范围内直接集成代码。直接集成的文件会保留版权头、许可证、来源提交和本项目修改说明；仅调研的项目会明确标注未集成。

应用图标使用了 Pictogrammers Material Design Icons 的 `file-compare` 符号，并按 Apache-2.0 许可证在 `THIRD_PARTY_NOTICES.md` 中注明来源和修改。

- [QHexEdit2](https://github.com/Simsys/qhexedit2)：从提交 `5b6b9f3b64805ed3614b9d6960bc4e8209d068e7` 集成 `chunks.*` 与 `commands.*`，许可证为 LGPL-2.1-or-later，作者为 Winfried Simon。为本项目增加修改字节计数、已打开输出设备的流式保存、写入长度/短写校验、空文件插入和单步撤销的等长多字节覆盖；修改处有注释。完整许可证位于 `src/third_party/qhexedit2/LICENSE.txt`。本项目继续使用自己的同步双栏差异渲染器。

- [VBinDiff](https://github.com/madsen/vbindiff)：大文件十六进制/ASCII 双视图与差异高亮。
- [ImHex](https://github.com/WerWolv/ImHex)：搜索、按起点/末尾/当前位置跳转、书签和补丁管理。许可证为 GPL-2.0，直接复用代码会影响本项目发布许可。
- [HDiffPatch](https://github.com/sisong/HDiffPatch)：大文件二进制差分与补丁，MIT 许可证，适合后续作为可选补丁能力集成。
- [QXlsx](https://github.com/QtExcel/QXlsx)：从提交 `4e82d6c0726dcc39020cc5491d0de77f787c18ef` 集成，MIT 许可证。当前仅用于选定工作表的只读读取和 TSV 转换；产品层限制 XLSX 包 64 MiB、单工作表 1000000 个单元格，拒绝公式和合并单元格，不支持 `.xls`。许可证与来源说明见 `THIRD_PARTY_NOTICES.md`。

按当前只读大文件比对定位，下一阶段优先实现流式十六进制/字符串搜索；补丁生成与应用应作为单独、明确标注的写操作功能。
