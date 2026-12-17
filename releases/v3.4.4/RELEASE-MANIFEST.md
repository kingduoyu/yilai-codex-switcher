# 易来 Codex 配置器 v3.4.4 发布清单

2026-12-17 发布 [v3.4.4](https://github.com/kingduoyu/yilai-codex-switcher/releases/tag/v3.4.4)，GitHub Release ID 为 485977114。Windows 和 macOS 使用同一源码提交 17e0b3ef535dd5bdff871c791f03d06fabed18ca。按 ID 核验草稿后正式发布，复核 stable latest 的标签、三个附件的名称、uploaded 状态、大小和 SHA-256，均与本地一致。

| 附件 | 字节 | SHA-256 |
| --- | ---: | --- |
| YilaiCodexSwitcher.exe | 4343808 | 29a39d69d1fbafb564ca30e2f7920721e540f19e11d6a19e6a3bb16feeb5ea25 |
| YilaiCodexSwitcher-macOS-universal.dmg | 5057775 | e7bcf50632049d69701abedcfb22d8d06186e34ebfcf8f1516c3e186ae471c54 |
| YilaiCodexSwitcher-macOS-universal.zip | 4331537 | 9a18dd88f63d45e5ed53c379b74317843ae82e7670a057fdbdad4c589e6a2ac3 |

## 验证

- Windows 构建、自测、模型列表、界面异常恢复、配置来源、模型更新和更新辅助程序的替换、哈希失败及启动失败回退均通过。隔离运行时使用模拟服务，覆盖 Codex CLI 0.163.0-alpha.10.2 和 0.177.1，未调用付费模型。
- [macOS 构建与更新测试](https://github.com/kingduoyu/yilai-codex-switcher/actions/runs/49999386672)通过。核验 arm64 和 x86_64、应用自测、DMG、ZIP 版本和应用内容哈希、原生更新重启及失败回退。两端截图显示 7 个模型，更新提示黄色像素检查通过，macOS 首次预览显示 GPT-6.2 Sol。
- 用修订版 6 目录验证旧缓存迁移。重新配置时，5.6 Sol 和 Terra 均切换到 GPT-6.2 Sol，保留其他有效选择和未启用的 profile。旧版用户应先升级软件。单独更新模型目录不会改写当前选择。

## 模型目录

频道提交 5c81565dab506a89c9cfa6aed3aff2b56a6bda94，公开频道修订版 7 已回读。[固定目录](https://raw.githubusercontent.com/kingduoyu/yilai-codex-switcher/17e0b3ef535dd5bdff871c791f03d06fabed18ca/model-catalog.json) SHA-256 为 1f41c76dd402d66c5fecb1030f6b2a30697e937083d34a46a1a80a18dabc2c50。

2026-12-17 参考 [Codex 模型文档](https://learn.chatgpt.com/docs/models)核对替代型号。本次移除 5.6 系列，默认改为 6.2 Sol。下表为逐项比对修订版 6 后沿用的目录值，6.1 Terra 默认值沿用项目兜底值。

| 模型 | context_window | max_context_window |
| --- | ---: | ---: |
| gpt-6-sol | 272000 | 272000 |
| gpt-6-astra | 272000 | 272000 |
| gpt-6.1-sol | 500000 | 872000 |
| gpt-6.1-terra | 272000 | 872000 |
| gpt-6.2-sol | 500000 | 872000 |
| gpt-6.2-astra | 272000 | 872000 |
| gpt-6.3-astra | 272000 | 872000 |

## 教程

[配置教程](https://api.yilai-ai.com/docs/tutorial/)和[兼容入口](https://api.yilai-ai.com/docs/tutorial/index.html)均返回 HTTP 200，页面与本地源文件的 SHA-256 均为 e2e41ac13d1f4ca69b6ae8d80acae60194bf1b26853d51df535334af600d81ad。已核对 v3.4.4、更新说明链接、两个固定下载地址和默认模型 gpt-6.2-sol。管理及公开设置中的 usage-guide 均指向固定地址，菜单未改动。
