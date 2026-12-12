# v3.4.2 发布清单

日期：2026-12-12（Asia/Shanghai）。本版新增官方 GPT-6.3 Astra（`gpt-6.3-astra`），并修复切换官方时旧易来模型 ID 残留导致的不兼容问题。

## 源码与验证

- 发布候选已合并到 `main`，发布标签 `v3.4.2`，标签目标提交：`02510c4befab93c318651e0da495a3eb7865509d`。
- Windows 工作流 `48926497401`：构建、原生自测、GUI 回归和附件上传通过。
- macOS 工作流 `48926812676`：通用构建、更新/回退回归、UI 截图和附件上传通过；runner 使用 `macos-15`。
- 独立模型频道 revision 4 已上线，指向提交 `7c7144fdd767177cb66754879ababde79857029e`；远端目录 SHA-256：`5801f43305fe170a91448a2eacba72e9029b3ec9b5459b6287e4b4dc294e590a`，在线下载核验一致。

## 固定附件

| 文件 | 字节数 | SHA-256 |
| --- | ---: | --- || YilaiCodexSwitcher-macOS-universal.dmg | 5060233 | 0c029fa2c08b024ec204c10b46a10fe98f6dfea4b52b64dce8801ac6ff4ae78d |
| YilaiCodexSwitcher-macOS-universal.zip | 4326927 | a701fc61c8312b59ea09a9e78efea153bc81853d44350b9fe333c1ec3623d859 |
| YilaiCodexSwitcher.exe | 4363776 | 70de755731dffa73065fb060c2fa9fffa6f45f1d2196cad68635e3f80ca6a8ab |
## Release

- GitHub Release ID `479138838`，发布时间 `2026-12-12T03:55:49Z`，正式、非草稿、非预发布；stable latest 已指向 `v3.4.2`。
- 三个附件均为 `uploaded`，远端大小和非空 digest 与本地产物一致；未回下载 Release 附件。

## 教程收尾

- 固定教程地址：`https://api.yilai-ai.com/docs/tutorial/`。
- 线上教程哈希：`2c25d5dd6ab41eeaedce2e097158dec813d39acf799326fe8ee8d7e2a70142b1`；兼容地址 `/docs/tutorial/index.html` 返回相同内容，HTTP 200。
- 页面显示 `v3.4.2`，更新说明链接指向 `v3.4.2`，Windows/macOS 下载链接均为 `releases/latest/download` 固定地址。
- 公开设置 `doc_url` 和 `custom_menu_items[id=usage-guide].url` 均为固定教程地址。
- 线上原页面备份：`/srv/sub2api-docs/private-backups/index.html.backup-20261212-v342`。