# florrio-world

目标：运行当前版本的原版 florr.io 客户端，自行实现可与其对接的权威服务端，尽可能覆盖当前全部玩法。

仓库包含固定原版客户端、数据与证据、分步实施计划，以及独立的 C++20 本地宿主。W1 已在本地放行：本地发现、网络适配、帧 codec、SQLite 访客身份与空档案已接通原客户端；登录后显示带 Ready 的开始页，点击后进入 Garden 世界，并覆盖 full/delta/delete/handle 复用与物理恢复。放行不等于协议完成，其余组件与 W2+ 玩法仍在推进。

- [实施计划入口](goals/README.md)
- [当前版本与证据边界](goals/00-current-version-and-evidence.md)
- [客户端文件清单](reference/client-manifest.json)
- [原版资源及提取结果](reference/2026-11-30/README.md)
- [当前协议与证据](docs/protocol/transport.md)
- [消息登记与未知项](docs/protocol/messages.json)
- [编码规范](docs/conventions.md)

冻结于 2026-11-30，入口实际加载的 build 为 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。这是采集日期，不是推定的版本发布日期。

需要 Node.js 22+、CMake 3.20+、C++20 编译器和 SQLite3 开发库；重新提取数据另需 Python 3。构建会获取固定 SHA-256 的 Boost 1.86 头文件归档，不依赖相邻仓库。可用 `-DWORLD_BOOST_ARCHIVE=/absolute/path/to/boost_1_86_0.tar.bz2` 提供同一哈希的离线归档。

```sh
npm run verify:reference
npm run inspect:client
npm ci
npm run build
npm start
```

打开 **http://localhost:8490/**。原版入口检查主机名，直接打开 `127.0.0.1` 会停在 Loading。Node 启动壳提供固定资源、发现和 socket 代理，并启动本仓库的 C++ 服务；默认存档为 `data/local/guests.sqlite`。端口可用 `WORLD_PREVIEW_PORT` 修改。只查看原始登录页可运行 `npm run preview:client -- --static`，此模式不应用网络适配、不启动后端。

验证入口：

```sh
npm run probe:client
npm run probe:codec
npm run test:wire
npm run build:dev
npm run test:unit
npm run test:browser -- --case 'W1-*'
```

浏览器工具锁定 `playwright-core`，使用已安装的 Chrome；默认 macOS 路径可由 `WORLD_BROWSER` 覆盖。`build:dev` 生成带只读测试状态的独立开发二进制，生产宿主不提供该路由。每次浏览器运行会保存 case 结果、真实 socket 字节、错误、外连检查和原版截图到 `reports/local/`；以报告中的实际 case 和状态为准。

运行副本只在已审计的两处 JavaScript 网络桥转换本地 URL，原 WebSocket 主机名检查和消息队列保留；Wasm 字节不变。派生脚本身份与替换前提见 [适配审计](docs/client-adaptations.json)。错哈希、错 build 或替换次数变化会停止启动。

`reference/` 中的原件与 `web/` 中的本地页面壳分开保存。原始游戏资源归其原权利人；它们作为本项目兼容性研究的固定输入，不赋予本项目对这些资源的再许可。字体许可随快照保存。
