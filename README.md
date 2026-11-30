# florrio-world

目标：运行当前版本的原版 florr.io 客户端，自行实现可与其对接的权威服务端，尽可能覆盖当前全部玩法。

本次交付是**版本调查、原版客户端文件、数据提取结果和分步实施计划**。游戏服务端尚未实现。

- [实施计划入口](goals/README.md)
- [当前版本与证据边界](goals/00-current-version-and-evidence.md)
- [客户端文件清单](reference/client-manifest.json)
- [原版资源及提取结果](reference/2026-11-30/README.md)

冻结于 2026-11-30，入口实际加载的 build 为 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。这是采集日期，不是推定的版本发布日期。

需要 Node.js 22+；重新提取数据另需 Python 3，无第三方 npm 依赖。

```sh
npm run verify:reference
npm run inspect:client
npm run preview:client
```

预览打开 **http://localhost:8490/**。原版入口检查主机名，直接打开 `127.0.0.1` 会停在 Loading。预览已验证可以显示原版登录界面、加载原版字体；它只提供静态资源，点击 Play as guest 之后所需的本地游戏服务仍待开发。端口可用 `WORLD_PREVIEW_PORT` 修改。

`reference/` 中的原件与 `web/` 中的本地页面壳分开保存。原始游戏资源归其原权利人；它们作为本项目兼容性研究的固定输入，不赋予本项目对这些资源的再许可。字体许可随快照保存。
