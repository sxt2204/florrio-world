# florrio-world

目标：运行当前版本的原版 florr.io 客户端，自行实现可与其对接的权威服务端，尽可能覆盖当前全部玩法。

仓库包含固定原版客户端、数据与证据、分步实施计划，以及独立的 C++20 本地宿主。W1 已在本地放行：本地发现、网络适配、帧 codec、SQLite 访客身份与空档案已接通原客户端；登录后显示带 Ready 的开始页，点击后进入 Garden 世界，并覆盖 full/delta/delete/handle 复用与物理恢复。

W2 已完成 G0–G5：`world_core`／`world_server`／`world_host`／`world_host_dev` 四个目标可从干净导出目录构建并启动，`server/core` 与 `server/sim` 不引用 wire 或网络层，正式宿主不含任何开发路由；类型化身份、可注入单调时钟与固定步调度、可分离 RNG 流、坐标空间契约、生命控制票据与确定性重放摘要均已落地。G2 从冻结 Garden TMJ/tileset 编译了 121×121、512 单位 tile、3345 个碰撞多边形的运行地图，并建立带空间索引、实体/刷怪/掉落容器和事件日志的 `WorldInstance`；G3 接入原生输入（当前 command 2）、碰撞移动与 `alive → dead → alive(new LifeId)` 生命/控制状态机；G4 完成 Basic/Rose/Missile 与低级怪的基础战斗、回充、因果事件链；W4.1 已把全部 118 花瓣 / 83 怪物 ID 落成目录并接入实体生成；G5 通过 `W2-01`..`W2-08` 原浏览器闭环验证双人同图、战斗死亡/Continue、三客户端掉落争抢与重启、断线重连、丢包/延时/饱和、手动/实时时钟与正式宿主隔离。完整内容、经济成长与特殊模式仍属 W4–W7。

W3.1–W3.6 已接入全量29份原地图资源和八张普通运行地图：Training Grounds、Garden、Desert、Ocean、Jungle、Ant Hell、Sewers、Factory。629个原对象、41条传送引用和21条已启用静态边均有明确状态；持续生态、检查点持久化、原 Continue/Ready 与 Yggdrasil 救援、同 socket 原地图切换和断线恢复已实现。迁移清理源投影与旧控制，目标 baseline 确认后才完成操作。官方生态概率、检查点次数及部分特殊规则仍待 W8 校准；附属实例和完整 AOI 分别留 W3.7/W3.8，详见[实施记录](goals/08-execution-backlog.md)。

- [实施计划入口](goals/README.md)
- [当前版本与证据边界](goals/00-current-version-and-evidence.md)
- [客户端文件清单](reference/client-manifest.json)
- [原版资源及提取结果](reference/2026-12-04/README.md)
- [当前协议与证据](docs/protocol/transport.md)
- [花瓣/怪物内容目录（118 / 83）](docs/catalog.md)
- [消息登记与未知项](docs/protocol/messages.json)
- [Passkey 注册、登录与兼容边界](docs/protocol/passkeys.md)
- [模拟契约（单位/时间/身份/RNG）](docs/simulation-contract.md)
- [Garden 编译地图与碰撞](docs/garden-map.md)
- [全量地图、对象与启用状态](docs/world-maps.md)
- [持续生态、检查点与迁移契约](docs/world-continuity.md)
- [原客户端地图切换消费者](docs/protocol/world-transfers.md)
- [玩家输入与生命状态机](docs/player-life.md)
- [基础战斗与提交顺序](docs/combat.md)
- [拾取提交契约](docs/pickup-transactions.md)
- [合成、库存与主副栏配装](docs/economy.md)
- [战斗投影与原件消费者](docs/protocol/combat-projection.md)
- [规则包参数与 LOCAL-CHOICE/UNKNOWN 登记](data/rules/rules.json)
- [复用台账](docs/reuse-ledger.json)
- [编码规范](docs/conventions.md)
- [录像 WebSocket 分析工具](tools/recording/README.md)

当前冻结于 2026-12-04，入口实际加载的 build 为 `367f7f58cf1d58cdab9c5375804f83d84adb471f`。这是采集日期，不是推定的版本发布日期。

本次客户端迁移同步更新帧 codec、双向命令、实体字段、profile v12 和诊断工具。变动的 opcode／ID 集中在 `server/wire/protocol.hpp`，浏览器工具对应 `tools/client/protocol.mjs`；运行时地址集中在 `tools/client/runtime-layout.mjs`。旧快照保留，录像按录制 build 选择 decoder。详见[迁移报告](reports/client-update-2026-12-04.md)。现已接通原生 Passkey 注册和登录，可绑定已有访客存档、跨浏览器恢复；访客仍保留原生倒计时后的 Skip 入口。

需要 Node.js 22+、CMake 3.20+、C++20 编译器、SQLite3 和 OpenSSL 3.0+ Crypto 开发库；重新提取数据另需 Python 3。构建会获取固定 SHA-256 的 Boost 1.86 头文件归档，不依赖相邻仓库。可用 `-DWORLD_BOOST_ARCHIVE=/absolute/path/to/boost_1_86_0.tar.bz2` 提供同一哈希的离线归档。

```sh
npm run verify:reference
npm run inspect:client
npm ci
npm run build
npm start
```

`npm run build` 产出两个宿主：`world_host`（正式，无开发路由）与 `world_host_dev`（带只读测试状态与投影/断线夹具）。`npm start` 使用正式二进制；浏览器验收脚本使用开发二进制。

打开 **http://localhost:8490/**。原版入口检查主机名，直接打开 `127.0.0.1` 会停在 Loading。Node 启动壳提供固定资源、发现和 socket 代理，并启动本仓库的 C++ 服务；默认存档为 `data/local/guests.sqlite`。端口可用 `WORLD_PREVIEW_PORT` 修改。只查看原始登录页可运行 `npm run preview:client -- --static`，此模式不应用网络适配、不启动后端。

本地启动默认跳过教程。现支持库存拖放装备／卸下、主副栏交换及单次／批量合成，配装和库存随档案持久保存。访客达到原客户端等级 10 后可在标题页设置一次永久唯一昵称；标题页、HUD 和其他客户端随后显示该昵称，不再显示 `Guest` / `Local guest`。`Z` 打开库存，`C` 打开合成，点击花瓣每次添加 5 件，`Shift+点击` 选择该类型与稀有度的全部可用花瓣后点击 Craft；`Alt+点击` 快速尝试 5 件，`Alt+Shift+点击` 快速合成全部。`1`–`5` 交换对应主副槽；概率与当前限制见[经济功能说明](docs/economy.md)。

验证入口：

```sh
npm run probe:client
npm run probe:codec
npm run test:wire          # 重新构建并运行内建测试，含分层与独立路径检查
npm run compile:world      # 校验并编译全部29份冻结地图
npm run test:maps          # 通用Tiled和原版全量地图测试
npm run test:unit
npm run test:economy       # 原版浏览器：装备、卸下、交换、合成与刷新恢复
npm run test:name          # 原版浏览器：设置永久昵称、标题/HUD 显示与重名拒绝
npm run test:passkey       # 原版浏览器：注册、跨浏览器登录、失败重试与重启恢复
npm run test:faces         # 原版浏览器：攻防嘴眼、正常颜色与四方向瞳孔
npm run verify:standalone  # 复制到临时目录、离线构建、跑测试并启动宿主
npm run test:browser -- --case 'W1-*'
npm run test:browser -- --case 'W3-*' --output reports/local/w3-browser
```

浏览器工具锁定 `playwright-core`，使用已安装的 Chrome；默认 macOS 路径可由 `WORLD_BROWSER` 覆盖。开发路由只链接进 `world_host_dev`；`verify:standalone` 会直接检查 `world_host` 二进制中不存在 `/world/test/` 字符串。每次浏览器运行会保存 case 结果、真实 socket 字节、错误、外连检查和原版截图到 `reports/local/`；以报告中的实际 case 和状态为准。

运行副本只在已审计的两处 JavaScript 网络桥转换本地 URL，原 WebSocket 主机名检查和消息队列保留；Wasm 字节不变。派生脚本身份与替换前提见 [适配审计](docs/client-adaptations.json)。错哈希、错 build 或替换次数变化会停止启动。

`reference/` 中的原件与 `web/` 中的本地页面壳分开保存。原始游戏资源归其原权利人；它们作为本项目兼容性研究的固定输入，不赋予本项目对这些资源的再许可。字体许可随快照保存。
