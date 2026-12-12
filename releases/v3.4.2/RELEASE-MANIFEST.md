# v3.4.2 发布清单

日期：2026-12-12（Asia/Shanghai）。本版新增官方 GPT-6.3 Astra（gpt-6.3-astra），并修复切换官方时旧易来模型 ID 残留导致的不兼容问题。

## 源码与验证

- 发布候选已合并到 main，主分支提交：d78c51c。
- Windows 工作流 48926497401：构建、原生自测、GUI 回归和附件上传通过。
- macOS 工作流 48926812676：通用构建、更新/回退回归、UI 截图和附件上传通过；runner 使用 macos-15。
- 独立模型频道 revision 4 已上线，包含 9 个模型；远端目录哈希已核验。

## 固定附件

| 文件 | 字节数 | SHA-256 |
| --- | ---: | --- |
| YilaiCodexSwitcher-macOS-universal.dmg | 5060233 | 0c029fa2c08b024ec204c10b46a10fe98f6dfea4b52b64dce8801ac6ff4ae78d |
| YilaiCodexSwitcher-macOS-universal.zip | 4326927 | a701fc61c8312b59ea09a9e78efea153bc81853d44350b9fe333c1ec3623d859 |
| YilaiCodexSwitcher.exe | 4363776 | 70de755731dffa73065fb060c2fa9fffa6f45f1d2196cad68635e3f80ca6a8ab |

## 发布状态

- 草稿 Release 已创建，待附件元数据核验后解除草稿。
- 教程页面同步及公开入口核验待发布收尾完成。