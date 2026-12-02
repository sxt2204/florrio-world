# 08 · 分步执行任务表与完成记录

按依赖实施，每个编号完成后填实际命令、产物 hash、报告路径、差异及下一项；不要只勾选“代码写过”。本表把大阶段拆成可独立审查的增量，具体实现步骤在相应章节。`→` 表示验收成立后进入下一项，不要求一次提交整个阶段。

阶段可以交叠：P0 的事务基础需提前供 W2 拾取使用；W4 的天赋效果先用固定档案夹具校准，真实购买/退点与 C7 的最终闭环在 W5.3 关闭；E5 先提供可用类型化夹具验证的经济契约，再和 W6 的 NPC 原界面联合验收。这些是同一实现的两个消费面，避免各自等待另一阶段“全部完成”。

## 当前交付记录

| 项目 | 状态 | 实际产物/边界 |
| --- | --- | --- |
| 官方入口当前 build 识别与核心文件 | 已完成 | JS/Wasm/font/HTML/图标/manifest；[哈希清单](../reference/client-manifest.json) |
| 原件静态结构与嵌入资源提取 | 已完成 | 252 文件及来源；[提取器](../tools/client/inspect_client.py)；WABT/REA 证据 |
| 原件目录数据导出 | 已实现可重放探针 | `probe:client` 重放两次导出并与归档逐字节比较；118 petal、73 mob、96 talent；Assembler 仍为占位 |
| 花瓣/怪物内容目录 | 已完成 W4.1 数据层 | `data/catalog/catalog.json`：118 花瓣 ID、83 怪物 ID（73 导出 + 10 名称缺口）；生成器、自检、启动加载与实体生成接入；旧 `w2-basic.json` 已删除 |
| 本地原件启动预览 | 已完成 | `localhost` 登录截图、字体/资源消费；未实现游戏业务 |
| wiki 与旧项目调查 | 已完成本轮研究 | 32 来源与冲突；逐文件复用审计；wiki 规则尚未全部实测 |
| 当前 wire 协议与游戏服务端 | W1 本地放行；W2 G0–G5 已完成 | 独立 C++20/Boost/SQLite 宿主、本地发现/适配、codec、身份/空档案、世界 full/delta/delete/复用、原 UI 可见场景与三种物理恢复全部有原浏览器证据；W2.1 的四目标与独立构建、W2.2 的 ID/时钟/数值/单位/RNG 契约、W2.3 的 Garden 编译地图/碰撞/索引、W2.4 的玩家输入/生命/控制状态机、W2.5 的基础战斗/回充/事件链、W2.6 的唯一拾取事务与阵亡/继续/重连、W2.7 的 W2-01..08 原浏览器闭环均已落地；完整内容与经济成长仍属 W4/W5 |
| 原服完整玩法采集 | 部分完成 | 入口和发现已观察；guest 停 Connecting，战斗/经济/特殊模式待采集 |
| W3.1–W3.6 持续世界 | 已实现本地闭环 | 29份地图资源、629对象、八图生态/检查点/救援、21条启用静态边、单进程迁移与目标确认；正文与验收见本章 W3 记录；官方数值校准、W3.7/W3.8 另列 |

## W0 → W1：先形成当前原客户端可消费的服务

| ID | 前置 | 执行动作 | 具体交付与退出条件 |
| --- | --- | --- | --- |
| W0.1 | 当前仓库 | 跑原件校验/提取，核对 core 与提取数据身份 | 两命令通过；原件不改；基线报告。当前已完成 |
| W0.2 | W0.1 | 将三类原导出与文本名、资源表/路由做差集 | 每个 ID/缺号/模板/历史资源有状态；[逐项清单](content-checklist.json) 为起点 |
| W0.3 | W0.1 | 实现 N1 自动探针重导目录，固定工具链 | 不依赖手工 bsk 会话可重复得到相同数据；Assembler 仍占位则报告 unknown |
| W0.4 | 正常线上入口 | 完成 CAP-01/02；定位 Connecting 的最后成功点 | 收到第一条实际世界状态，或明确保留阻塞及对应静态恢复路径；不宣称已采战斗 |
| W0.5 | W0.2 | 建规则/消息/字段/差异登记 schema | 每个值可追当前原件/运行时/wiki/暂定；unknown 不填0 |
| W1.1 | W0.1 | N2：恢复 matrix、green后缀、region/server-ID/URL | 发现与邀请/错误路径样本，实际请求链逐段定位 |
| W1.2 | W1.1 | N3：完成最小本地网络适配与错误界面 | 原版不访问官方世界服务；无原件覆盖，错build拒绝 |
| W1.3 | W0.1 | N4：从当前 send/queue poll 追帧层和字节工具 | current reader/writer/帧变换与原件消费fixture；旧常量不混入 |
| W1.4 | W1.3 | 恢复连接、访客/已有档、基础档案与目录消息 | 同一本地身份可恢复；空档不循环Connecting或刷新 |
| W1.5 | W1.3 | N6：实体header/mask/handle/控制与地图字段 | 原件消费full、delta、delete；每字段有读取位置 |
| W1.6 | W1.4/5 | P0/P1最小本地宿主与wire/browser入口 | 原UI能进入一份合法世界状态；有真实socket及最终画面 |
| W1.7 | W1.6 | ACK/序号/可靠请求/重连和非法帧边界 | 重复请求不重复副作用、过期包不回退；W1报告列未知字段 |

W0.4 的线上连接障碍不妨碍 W1.1/1.3 的本地静态分析。若暂时只能靠原件消费者建立最小回复，就明确证据等级，后续用线上采集校准；不能把该路径误记为真实原服抓包。

### W1 实施记录（2026-11-30，进行中）

当前 build 为 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`；原件清单 SHA-256 为 `af4b78612f379d3667c89a5f9fe1713ed0a4f8c595b45d2fe24be38d6169776a`。服务端改动尚未提交，不以不存在的 revision 充当验证身份。

| 项目 | 已有产物与证据 | 退出条件状态与残余未知 |
| --- | --- | --- |
| W1.1/1.2 | [发现链与 fixture](../docs/protocol/discovery.md)、[两处网络适配审计](../docs/client-adaptations.json)；浏览器 offline/empty 发现失败显示明确的本地重试状态，无官方外连 | **已关闭**（`W1-discovery-failure`）。残余：其他地图与完整邀请业务未实测，静态 fixture 不等于全部原 UI 路径 |
| W1.3 | [codec](../docs/protocol/codec.md)、500 组原件函数样本（476 合法字节/状态一致，24 本地明确拒绝）；reader/writer 边界测试 | **已关闭**。残余：后续消息逐项恢复，不宣称全协议完成 |
| W1.4 | SQLite 访客 token、原命令 8/59 与版本11空档；`W1-identity` 新 context 与宿主重启后的同身份恢复、`W1-boot` 空档不刷新 | **已关闭**。残余：官方新号赠送规则、完整档案字段未知 |
| W1.5/1.6 | [投影字段](../docs/protocol/projection.md)、[字段字典](../docs/protocol/projection-fields.json)、[静态证据](../docs/protocol/evidence/projection-static.json)；`W1-start` 在原浏览器消费开始页（无 player、view flag 4、Ready/Garden）并通过 C→S 25 进入世界；`W1-world` 消费 full、delta、delete、handle 复用、旧 generation 删除、过期包，并对每步做可见场景采样（full/delta 角色像素 987/1334、质心相对裁剪中心 (0,0.2)，删除步 0）；`W1-unconfirmed`、`W1-rebuild` 覆盖未确认投影的两种恢复 | **已关闭**。残余：组件 2/6/7/11 的业务字节含义、其余组件 full schema、跳过字节语义、其他地图资源字段仍未知；start-page/Ready 的官方服务器行为未采集 |
| W1.7 | [可靠请求与 ACK 恢复](../docs/protocol/transport.md)、[消息登记](../docs/protocol/messages.json)；1/2/25/26/51/65/87/93 边界已读出；25 的 `1` 是权威开始转换，65 每记录 14 字节且仅推进 ACK，1 的渲染状态与 93 聊天边界不阻塞后续 65；`W1-world` 断言重复请求不重复副作用、过期包不回退，`W1-idle` 验证 70 秒静止后 ACK 未停且移动恢复，`W1-start` 用开发 notice fixture 验证原版 system message UI；`W1-wrong-build` 拒绝错 build 且不改登录 UI；`W1-reconnect`、`W1-unconfirmed`、`W1-rebuild` 覆盖三种物理恢复 | **已关闭**。残余：1/65 字段业务含义、25 其他取值、93 聊天投递/路由语义、官方回执驱动的 baseline 保留策略未知 |

`npm run test:browser -- --case 'W1-*' --output reports/local/w1-all` 的十一个 case（`W1-boot`、`W1-start`、`W1-chat`、`W1-idle`、`W1-identity`、`W1-discovery-failure`、`W1-reconnect`、`W1-world`、`W1-unconfirmed`、`W1-rebuild`、`W1-wrong-build`）在 2026-12-01 本地全部通过，报告写入 `reports/local/w1-all/report.json`。该报告记录冻结清单文件数（280，其中 9 个由预览壳提供）、每个 case 的真实 socket 开启/关闭/协议结果数量，以及“已恢复消息 / 只读出但语义待证 / 尚未接入 UI”三张清单；三张清单的正文维护在 [messages.json](../docs/protocol/messages.json) 的 `releaseStatus`，报告直接引用同一来源，避免文档与报告分叉。报告目录是本地生成物、不入库，重跑会覆盖。

W1 放行的两处实测修正值得单独记录：

- **transform 顺序**：组件 4 的两个 f32 是 vertical、horizontal（与相机字段 94/95 同序），不是自然 (x,y)。按 (x,y) 发送时原浏览器把角色画在世界点 `(24320,20736)`（相机 `(20736,24320)`），中心采样区 0 个角色像素；改为 (y,x) 后角色落在屏幕中心。字节级原生测试、读取端与服务端 writer 已同步修正。
- **恢复内容**：客户端确认过 tick 时只重播未读投影（一帧一条），从未确认时删除本世界全部 handle 后整份重建。原先把整份世界直接重发会造成 region/view 重复并让原渲染器内存越界（`W1-unconfirmed` 改造前实测的 wasm 栈为 `f1938`→`f1251`→`f450`→`f2584` 越界）。

## W2：单图真实游戏闭环

| ID | 前置 | 执行动作 | 具体交付与退出条件 |
| --- | --- | --- | --- |
| W2.1 | W0.1 | G0：独立CMake/core/host与最小工具移植 | 干净目录可编译；无相邻仓库路径 |
| W2.2 | W2.1 | G1：ID/时钟/数值/单位/RNG契约 | 固定输入重放一致，官方未知参数显式登记 |
| W2.3 | W2.2、W0地图 | G2/M1：导入Garden出生/可移动区域与索引 | 原件地图、碰撞overlay、原图坐标样本吻合 |
| W2.4 | W1.6、W2.3 | G3：玩家输入、活体/控制/离场状态机 | 四方向、攻防、停止、重复身份通过 |
| W2.5 | W2.4 | G4：Basic/Rose/弹体与低级怪基础战斗 | 一次真实碰撞→伤害→死亡可追踪，花瓣回充显示成立 |
| W2.6 | W2.5 | 最小拾取事务、阵亡/继续/重生/重连 | 唯一入库，旧生命输入失效，重启保留已提交经济结果 |
| W2.7 | W2.6 | G5：隔离A/B真实实时双人，W2-01..08 | 页面/socket数量稳定、最终画面与权威状态一致 |

### W2 G0/G1 实施记录（2026-11-30）

基线：build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`，清单 SHA-256 `af4b78612f379d3667c89a5f9fe1713ed0a4f8c595b45d2fe24be38d6169776a`。服务端 revision 由 configure 时的 git HEAD 注入；本次验收的构建来自提交 `2654f8fdedd5`、`revisionDirty: false`，重新 configure 后会显示当时的 HEAD，复现时以启动日志实际值为准。数据侧身份用内容摘要（规则包、地图包、清单）固定，不依赖提交号。

| 项目 | 已有产物与证据 | 退出条件状态与残余未知 |
| --- | --- | --- |
| W2.1 G0（独立构建） | 根 [CMakeLists.txt](../CMakeLists.txt) 四个目标 `world_core`/`world_server`/`world_host`/`world_host_dev`；[依赖锁](../cmake/dependencies.lock.json) 固定 Boost 1.86 + SQLite3；[构建身份](../cmake/BuildIdentity.cmake) 注入 revision/buildType/compiler；[复用台账](../docs/reuse-ledger.json) 11 条（含提交 SHA、源符号、文件哈希、A/B/C、目标文件、验证用例 ID）；`world_standalone_check` 目标与 `world_standalone_paths` 测试禁止相邻仓库路径 | **已关闭**。`npm run verify:standalone` 把源码复制到临时目录（跳过 `reference/`、`build/`、`node_modules/`、`reports/`），用锁定归档离线 configure、build、ctest 并启动宿主；报告 `reports/local/w2-g0g1/standalone.json`。残余：Boost 首次构建仍需网络或 `WORLD_BOOST_ARCHIVE`；复用台账中标注 `reviewed-not-ported` 的条目属于 W5/W8，不计为已移植 |
| W2.1 G0（模块边界） | 目录固定为 `server/{core,net,wire,app,world,sim,catalog,store}`、`data`、`tests/{native,fixtures,browser}`；`world_layering` 测试按 include 前缀校验单向依赖 | **已关闭**。`server/core` 只依赖 `core`，`server/sim` 只依赖 `core`/`sim`；`sim/authority.hpp` 不得出现 `wire/`。残余：`app → wire` 仍以头文件直接包含 DTO，未来若引入独立 DTO 层需同步本测试 |
| W2.1 G0（开发路由隔离） | 开发路由抽到 [dev_routes_enabled.cpp](../server/net/dev_routes_enabled.cpp)，正式构建链接 [dev_routes_disabled.cpp](../server/net/dev_routes_disabled.cpp)；`world_host` 与 `world_host_dev` 都默认构建 | **已关闭**。`verify:standalone` 直接扫描二进制字符串：`world_host` 出现 `/world/test/` 次数为 0，`world_host_dev` 为 4；`tests/host-http.test.mjs` 对正式宿主的四类测试路由断言 404 |
| W2.2 G1（身份/时钟/数值/单位/RNG） | [模拟契约](../docs/simulation-contract.md)；[规则包](../data/rules/rules.json)（5 个 `LOCAL-CHOICE`；两个坐标比例已由 G2 恢复为 `MEASURED`）；[客户端身份包](../data/client.json)；[Garden 地图包](../data/maps/garden.package.json)（G2 后为 `compiled`，TMJ SHA-256 `798fd499…`，编译资产 SHA-256 `eb566a7c…`）；`server/core/{bytes,id,math,numeric,clock,rng,hash,json,spatial,coordinates}`、`server/sim/{entity_store,authority,state_digest,replay}`、`server/world/instances` | **已关闭**。`world_core`/`world_simulation`/`world_catalog` 三组原生测试覆盖 varuint 溢出、f32/角度/量化边界、SHA-256 向量、追赶与时钟回退、RNG 流隔离、四叉树对拍、`UNKNOWN` 比例拒绝、生命票据与重放摘要。残余：官方 tick 率/投影节奏/输入单位/停止阈值/PRNG/同时连接策略全部未采集；Garden 可移动区域与 tile↔模拟比例待 G2 与 CAP-02 恢复 |

G0/G1 的退出证据命令（2026-11-30 本地执行）：

```sh
npm run build                                        # 四目标全部构建通过
ctest --test-dir build/world/native --output-on-failure   # 8/8 通过
npm run test:unit                                    # 15/15 通过
npm run verify:standalone                            # 干净目录 8/8 通过，二进制路由检查通过
npm run test:browser -- --case 'W1-*'                # 9 个 W1 case 通过（未回归）
```

重放固定输入：`tests/fixtures/replay-g1.json` → 状态摘要 `abef803c8bb0b84d1e8905c248681a67c9ed2d1ba0e1ce7fe8ada7a9352377c0`（`world.state-digest/1`，tick 10，applied 6 / stopped 1 / rejected 3），已随仓库固定为 `replay-g1.expected.json`；只有伴随 [模拟契约](../docs/simulation-contract.md) 的显式变更才可重生成。

已知不稳定项：首次整套浏览器运行时 `W1-world` 曾因 10 秒等待超时而失败（客户端当时停在空 tick，未收到 spawn full），单独重跑与随后整套重跑均通过；该现象在本次改动之前已有同类风险（Ready 点击与客户端加载竞争），本轮未修改客户端路径，记为待观察而非已修复。

### W2 G2/G3 实施记录（2026-11-30）

基线仍为 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。G2/G3 没有修改原件，只新增编译地图/世界/输入模块与开发 fixture。

| 项目 | 已有产物与证据 | 退出条件状态与残余未知 |
| --- | --- | --- |
| W2.3 G2（最小 Garden 世界与内容输入） | [Garden 编译地图](../docs/garden-map.md)与 `data/maps/garden.compiled.json`（602606 字节，SHA-256 `eb566a7c500d9c659392719a6f5d3c25df7fe8a5a9867b35c7ef49df39fd6b26`）；121×121、512 单位 tile、3345 个 tile-objectgroup 碰撞多边形、41 spawn area、20 checkpoint、8 warp；`server/world/garden_map.*` 的 QuadTree/圆-多边形碰撞；`server/world/world_instance.*` 的实例、实体 profile、宠物/怪物/掉落容器、事件日志与入队接口；Basic/Rose/Missile/Rock/Ladybug/Baby Ant 开发 fixture；`W2-G2` 浏览器 case 证明原版内存安装了 32772–32777 六个额外实体 handle，画面继续绘制 Garden/玩家 | **已关闭 G2 退出条件**：编译地图、碰撞 overlay、出生点/坐标样本与原件消费吻合；原件地图、自身、花瓣和怪物均被消费。残余：`covers_everything` 的水/泥土/城堡中心可行走语义需 CAP-02 逐区域复核；完整地图层数据保留在冻结 TMJ，运行资产只编译碰撞/生成点/传送/检查点；生态刷怪与掉落归属仍留给 G4/W3 |
| W2.4 G3（玩家控制与生命状态机） | [玩家生命契约](../docs/player-life.md)、`server/sim/player_input.*`、`server/sim/player_session.*`；command 65 的 14 字节边界与相对极坐标语义；`LifeAuthority` 移动过滤器接入 `GardenMap::resolve_move`；重复连接重绑控制、死亡/重生新 `LifeId`、断开保留/主动离场删除、旧输入/旧序列拒斥；`W2-G3` 浏览器 case 验证原版四方向、attack/defend、停止、死亡后输入无效、重生 LifeId 改变；原生 `world_world` 覆盖重复身份/旧 life/旧 ACK/重复退出/同时连接边界 | **已关闭 G3 退出条件**：四方向、攻防、停止和重复身份均通过。残余：command 65 bit0/bit1 的左右键标签、官方 movement speed/acceleration 与真正停止阈值仍是 LOCAL-CHOICE；原版 Continue/退出按钮的精确请求、尸体/召唤物/弹体存续逐类规则未恢复（不能复制 Wave opcode 21/34）；主动切图只保留 `LeaveKind::transfer` 事件类型，实际跨图在 W3 |
| 验证 | `npm run compile:map`（compiled SHA 见上）；`ctest --test-dir build/world/native --output-on-failure` 9/9；`npm run test:unit` 15/15；`npm run verify:standalone` 9/9；`npm run test:browser -- --case 'W1-*'` 9/9；`--case W2-G2`、`--case W2-G3` 通过。报告目录：`reports/local/w2-g2/`、`reports/local/w2-g3/`、`reports/local/w2-w1-regression2/` | **通过**。这些是本地生成物，不入库；重跑会覆盖 |

### W2 G4/G5 实施记录（2026-11-30）

基线仍为 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`；未修改原件。本次实现提交为 `c954682b5d60`；`reports/local/w2-final4` 与 `w2-w1-regression4` 生成于提交前的工作树（native log 记录 revision `d0aae3502954`、`revisionDirty: true`），复现时以重新 configure 后的启动日志实际值为准。G4/G5 的浏览器报告都是本地生成物，重跑会覆盖。

| 项目 | 已有产物与证据 | 退出条件状态与残余未知 |
| --- | --- | --- |
| W2.5 G4（基础战斗、回充与事件顺序） | [战斗与提交顺序](../docs/combat.md)、[战斗投影](../docs/protocol/combat-projection.md)、`server/wire/combat_projection.hpp`、`server/world/world_instance.*`、`data/catalog/catalog.json#localSimulation`、`data/rules/rules.json`；`world_combat` 原生测试；`W2-03`/`W2-04`/`W2-08` 浏览器 case | **已关闭 G4 退出条件**：真实 Garden 坐标上完成一次花瓣/本体接触→HealthChange（cause/attacker/owner/life/tick）→唯一死亡→掉落→拾取；Basic/Rose/Missile/Rock/Ladybug/Baby Ant 的行为、接触冷却、花瓣回充新代际、Missile 首撞/寿命、Rose 治疗、两人竞争与击退均有原生断言。残余：全部伤害/冷却/半径/速度/AI 为 LOCAL-CHOICE；分节共伤、护甲/debuff、PvP、完整效果族、命中闪光/伤害数字/拾取飞行动画仍 UNKNOWN，留 W4 |
| W2.6（最小拾取事务、阵亡/继续/重生/重连） | [拾取提交契约](../docs/pickup-transactions.md)；`server/store/guests.*` schema v2、`pickup_operations` 不可变账本、`pickup_outbox`、`user_version` 迁移；`world_store`/`world_world_session` 原生测试；`W2-04`、`W2-05`、`W2-06` 浏览器 case | **已关闭退出条件**：世界同步调用 `Guests::pickup`，只有 SQLite `BEGIN IMMEDIATE` 提交成功才删除掉落/投影 pickup；同 key 重放不重复奖励、异账号 claim/冲突拒绝、崩溃回滚、重启恢复库存/版本/未投递通知；原版 Continue 请求91+16创建新 LifeId/EntityId 并删除尸体，旧 life/旧 ACK/旧输入不移动新生命。残余：官方掉率、共享/归属规则、新号赠送仍 UNKNOWN |
| W2.7 G5（隔离真实浏览器闭环） | `tools/client/w2-cases.mjs` 的 `W2-01`..`W2-08`：单人四方向/攻防、双人同图、墙/角落/花瓣碰撞、正常战斗阵亡+原 Continue、掉落三客户端争抢/重连/重启、物理断线重连+重复身份重绑、丢包/延时/抖动/队列饱和、手动时钟与实时时钟及正式宿主无开发路由；报告 `reports/local/w2-final4/report.json`；W1 全回归 `reports/local/w2-w1-regression4/report.json` | **已关闭 G5 退出条件**：10 个 W2 case（含 W2-G2/G3）全部通过；每个 case 记录真实 socket 开关、协议结果数与最终画面；最终页面 tick 不超过服务端已发送 tick，控制 handle 与权威 body 一致。残余：W2-06 的“替换 document 旧输入/旧 ACK”由 `world_session_test` 原生覆盖，浏览器 case 覆盖物理断线重连与重复身份重绑定；真实跨进程/公网条件仍留 W9 |
| 验证 | `npm run build`；`ctest --test-dir build/world/native --output-on-failure` 11/11；`npm run test:unit` 18/18；`npm run verify:standalone` 11/11；`npm run test:browser -- --case 'W2-*'` 10/10；`npm run test:browser -- --case 'W1-*'` 9/9 | **通过**。所有战斗/拾取数值仍是本地选择，不能据此宣称官方同版校准 |

### W4.1 内容目录（2026-12-01）

| 项目 | 已有产物与证据 | 退出条件状态与残余未知 |
| --- | --- | --- |
| W4.1 C0/C1（花瓣/怪物目录） | [内容目录](../docs/catalog.md)、[`data/catalog/catalog.json`](../data/catalog/catalog.json)、生成器 [`tools/catalog/generate.py`](../tools/catalog/generate.py)；118 花瓣 ID `1..118` 连续，83 怪物 ID（`1..84` 去掉调试用 57；73 导出 + 10 名称缺口，含 Crystal）；每个 ID 固定 10 个稀有度槽，`raw` 保留导出原对象，`derived` 只做机械投影；启动时校验 schema/计数/ID/10 档并写入 startup/health 记录；`WorldInstance` 的生成、类型、显示名、生命/伤害/回充/激活值均改为目录驱动，旧三花瓣/三怪物占位目录已删除 | **数据层已关闭**。剩余未知：10 个名称缺口的数值/AI 未导出；稀有度继承与默认值、全部 118 花瓣效果族、83 怪物 AI、掉落权重和官方服务端结算仍未恢复；`localSimulation` 的起始装备/生态/半径/行为族为 LOCAL-CHOICE。`catalog:check` 与 `ctest` 只证明目录与当前导出/代码一致，不证明官方行为 |

W2 已通过单图基础闭环，W3.1 的前置 W2.3 已满足。

## W3：完整持续世界

| ID | 前置 | 执行动作 | 具体交付与退出条件 |
| --- | --- | --- | --- |
| W3.1 | W2.3 | M0/M1：全量map/tileset转换、GID翻转、图层/形状 | **已完成**：29文件逐个报告，启用与历史分开；索引与独立几何对照 |
| W3.2 | W3.1 | M2：所有对象类型与typed属性，warp graph | **已完成**：629对象原属性可对照；41引用保留动态目标状态 |
| W3.3 | W2.5、W3.2 | M3：分区生态、种群/密度/难度/rarity | **已完成本地实现**：固定seed/4096样本/点人口事件，无人区持续；官方公式另列校准 |
| W3.4 | W2.6、W3.2 | M4：检查点/普通复活/救援 | **已完成**：同级/跨图/连续死亡/断线与Yggdrasil救援；次数规则未臆定 |
| W3.5 | W3.2、W1.7 | M5：单进程传送状态机、清baseline/换控制 | **已完成**：21条静态边、拒绝/回滚/重试/目标首帧前断线、旧回执隔离；无双活体 |
| W3.6 | W3.5 | 主图及Ant Hell/Sewers/Factory路由生态接入 | **已完成**：八图出生→战斗→拾取→死亡→Continue/Ready→进出原UI流程 |
| W3.7 | W3.6 | M6：Mound/Worm实例所有权与返回 | 1..5资源不合并；父实体死亡、多人/空实例/重连通过 |
| W3.8 | W3.6 | M7：每连接AOI与可靠事件/发送背压 | 与全量参考对照，不漏分节/owner引用或已提交业务结果 |

### W3.1–W3.6 实施记录（2026-12-02）

前置 W1.7、W2.3、W2.5、W2.6 已满足；本轮同时回归 W1/W2。冻结 build 和 manifest SHA 与上文一致，280份原件未修改。实现基于 `5ff12c60548b9412d6ca6ae2c0efd834749c6de6` 的未提交工作树，不以该提交冒充新实现 revision。地图 index SHA-256 为 `3240fe62e823b26eb4114e47fcd82f23424391d6f3bcff0aff123981856c5739`；运行 Garden compiled SHA-256 为 `fa15d26fa77e9d694bd601bd1c59a97c94cda39022ed23abe54d30b3f5af43d4`。startup/health 另行报告 index 和运行地图身份。

| 项目 | 实际产物与退出条件 |
| --- | --- |
| W3.1 / W3.2 | [`compile_world.py`](../tools/maps/compile_world.py)、[`index.json`](../data/maps/index.json)、[`report.json`](../data/maps/report.json)、29份 compiled；[地图说明](../docs/world-maps.md)。629对象、27,328碰撞多边形、444 spawn、88 checkpoint、44 warp/落点逐个保留；41条有向引用中39条具名可解析、2条显式动态Pyramid。八图21条静态边启用，历史/Crystal/Hel/附属实例不误开放。编译逐字节确定，坏原件/缺依赖拒绝且保留上次成功产物；原生随机空间查询与独立穷举几何对照 |
| W3.3 | [`world_instance.*`](../server/world/world_instance.hpp) 的持续分区生态；11个point保持独立；force/max、权重、人口/阻塞/rare计量；观察者离开与无人重补测试。512种子4096样本验证本地分布。Training Dummy 使用独立kind57，不扩充83个正常mob目录。精确本地公式与原服未知见[持续世界契约](../docs/world-continuity.md) |
| W3.4 | SQLite schema8 `world_progress`、触碰先提交、同级替换与安全fallback、跨图携带原检查点、连续死亡与新生命隔离；原 Continue/Ready；双原客户端Yggdrasil飞行救援、冷却和无额外经济奖励。原生覆盖持久提交失败及失效检查点，浏览器同级两点各重复死亡两次并物理重连；未知次数未采用wiki“两次” |
| W3.5 | [`world_router.*`](../server/app/world_router.hpp)、[冻结消费者](../docs/protocol/world-transfers.md)；目标预留→源移出→目标唯一活体→目标进度持久提交及baseline确认完成，操作ID冲突/重试有稳定结果；先删除源region/view/所有handle并清投影缓存/旧ACK授权，目标full baseline保持tick和可靠序号。原生逐一21具名迁移及21源入口触发，额外目标接收拒绝后回滚恢复唯一源生命；数据库故障注入验证失败期间不完成、恢复后重试提交；浏览器21边及两轮目标首帧前断线/重放确认，库存所有者不复制 |
| W3.6 | Training Grounds/Garden/Desert/Ocean/Jungle/Ant Hell/Sewers/Factory 各自独立实例及生态；原客户端真实地图资源、单一region/view、画面持续绘制，真实鼠标战斗/移动拾取、库存持久更新、正常接触阵亡与Continue/Ready、出图再回图；开发夹具只布置权威实体，不改原件/自绘UI |

验证命令：`npm run build:dev`；`ctest --test-dir build/world/native --output-on-failure` **15/15**；`npm run test:unit` **19/19**；`npm run test:maps` **11/11**；`catalog:check`、`behaviors:check`、`verify:reference` 均通过。`npm run verify:standalone` 在无相邻仓库、reference、node_modules 的临时导出目录离线构建并跑 **15/15**，启动正式宿主并核验无开发路由，报告 `reports/local/w2-g0g1/standalone.json`。

原浏览器验收共 **35个不同用例全部具有通过证据**：W1 **11**、W2 **11**、W3 **13**。`npm run test:browser -- --case '*' --output reports/local/w3-accepted` 为 **34/35**；静态边遍历期间玩家被自然怪物击杀，原始失败报告保留。该用例改用既有手动时钟和空场夹具，并在迁移前推进排队的重连控制变更，随后 `npm run test:browser -- --case W3-static-edges --output reports/local/w3-edges-accepted` **1/1通过，覆盖21/21条边**。这不是宣称某一次全量运行35/35；汇总逐项指向真实通过报告，见[机器可读验收记录](../docs/verification/w3-acceptance.json)。八图自然生态/战斗/死亡另有独立原UI用例，未因路由测试隔离而取消。

`W1-idle` 继续保留70秒静止及随后真实鼠标移动断言，使用空场夹具避免将普通生态阵亡误判为协议停滞。W3八图还核验过渡文字消失后的实际画面；逐case状态、真实socket、原件错误/外连、迁移确认及最终截图均在对应 `report.json`、`*-state.json` 和 PNG，本地生成物不入库。验收JSON记录原件/地图/运行源码指纹与原报告哈希。

验收修正包含：旧输入不能经pending队列绕过目标回执；新生命必须离开warp再武装，Ant Hell检查点复活不会立即出图；Factory拾取夹具按真实碰撞选择可达点；目标首帧前断线恢复同时删除源region/view；目标进度写入失败保持 `worldProgressPending` 并重试，失败期间收到回执也不能关闭操作。官方生态概率、team/延时单位、检查点次数/降级与救援资格仍按本地选择/UNKNOWN公开，不计入同版一致率，最小校准实验已列入契约。

W3.7 附属实例所有权和生命周期、W3.8 完整AOI/可靠引用验收仍待各自实现。现有空间兴趣查询与慢连接写入期限只算W3.8部分基础，不将本轮普通八图常驻生命周期冒充附属实例TTL。

## W4 → W5：完整内容与经济成长

| ID | 前置 | 执行动作 | 具体交付与退出条件 |
| --- | --- | --- | --- |
| W4.1 | W0.2/3 | C0/C1：导出默认值/继承、sid与wire-ID | 118/83/96 及名称差集可解释；稀疏记录保留语义 |
| W4.2 | W4.1、W2.5 | C2/C3：所有花瓣按行为族和合法rarity接入 | 逐项清单有实际效果/限制/组合测试；无只库存不作用占位 |
| W4.3 | W4.1、W3.3 | C5：怪物AI/变体/部件/NPC差集 | 追击/退避/召唤/分节/首领等逐族，导出缺项继续恢复 |
| W4.4 | W4.2/3 | C4/C6、C7效果部分：状态/伤害/敌友、掉落与天赋效果夹具 | 关键组合与同时死亡可重复，实际结算有证据；购买验收转W5.3 |
| W4.5 | W4.4、W5.3 | C8/C9：全内容矩阵与表现/性能回归 | 当前启用项逐个测试；未知/不支持仍在覆盖分母 |
| W5.1 | W2.6 | E0/E1/P0：档案schema、提交契约、库存/主副槽/图鉴 | 服务器权威恢复，数量与装备一致、错误路径明确 |
| W5.2 | W4.1、W5.1 | E2：制作/批量/失败/保底候选与持久结果 | 真实原UI结果、扣除/产出、重试/断线幂等；旧Wave算法不沿用 |
| W5.3 | W5.1、W4.4 | E3/C7：XP/等级/TP/天赋依赖、购买和重置 | 96导出节点与缺项核对；成本/效果/返还事务成立 |
| W5.4 | W5.1/3 | E4：吸收/教程/成就/一次性奖励 | 首档/老档、重复领取、崩溃恢复不重复奖励 |
| W5.5 | W5.2/4 | E5/P0–P2：商店/NPC经济契约、账本/迁移和故障验收 | 类型化夹具先通过；原NPC界面与W6.4联合关闭，事务/恢复边界成立 |

上表 E/P、C 任务的细节以 [04](04-combat-and-content.md) 与 [05](05-economy-and-progress.md) 为准。若实现者发现子任务编号有合并或新增，应同步本表的名称及产物，不按编号凑“已完成”数量。

## W6 → W7：多人社交与全部特殊玩法

| ID | 前置 | 执行动作 | 具体交付与退出条件 |
| --- | --- | --- | --- |
| W6.1 | W3.5、W5.1 | S0/S4：现行UI动作目录、小队公开/邀请/退出 | 两人/四人、满席、队长断线、跨地图与重复加入 |
| W6.2 | W6.1、W4.4 | S4：小队贡献/共享/可见、队员装备/复活关系 | 原件多人结果与权威贡献一致，不套旧波次迟入规则 |
| W6.3 | W5.5、W6.1 | S5/S6：聊天/命令、公会身份/成员/操作 | 原UI完整成功与失败；权限/重复/重连场景 |
| W6.4 | W5.5、W4.3 | S1/S2/S3：Trader/Gambler/Oracle/Assembler等NPC逐选项 | 取消/刷新/超时/二次提交、不足货币、库存限制及原UI反馈 |
| W7.1 | W3.7、W6.2 | S8：Hel与特殊标记/敌友/死亡/去向 | 正常/组队/重连/资格失效、奖励一次性 |
| W7.2 | W3.5/7 | S10：Pyramid布局生成/下发/重排 | 确认输入来源；布局版本/碰撞/在场玩家/首领处理一致 |
| W7.3 | W3.7、W5.5 | S10：Crystal Room实例/资格/交互/结算 | 属性消费者恢复；成功/失败/多人/断线生命周期 |
| W7.4 | W6、W7.1 | S9：Rift主子场/危险区/胜利/积分奖励 | 进入资格、跨区、淘汰、结算、重连及活动时钟 |
| W7.5 | W5.4、W6.4 | S3/S7/S11：日挑战/Plinko/其他当前可见入口 | UI/key/消息差集没有遗漏；历史玩法不错误启用 |

S 编号的分项与原件/社区证据边界见 [06](06-social-and-special-modes.md)。未知的概率、规则或动态消息不凭 wiki 冲突任选一个；把最小判别实验写入 U 表。

## W8 → W10：校准、可靠性与独立交付

| ID | 前置 | 执行动作 | 具体交付与退出条件 |
| --- | --- | --- | --- |
| W8.1 | W2起持续 | V3：逐ID/rarity/map/action覆盖表 | 代码、消费证据、场景、差异一一关联，分母公开 |
| W8.2 | W4–W7 | V4：数值/状态顺序/AI/概率校准 | 明确样本/容限；wiki/本地设定不混为官方已证实 |
| W8.3 | W8.2 | 公开剩余差异与未知项，修复可复现偏差 | 所有已确认规则与原件兼容；未确认参数有下一实验 |
| W9.1 | W3.8、W5.5 | V5：单图热点/多图/AOI/慢连接压力 | 指定硬件场景下tick/带宽/队列/DB有界；超目标策略明确 |
| W9.2 | W9.1 | 按证据拆多进程路由/账号租约/迁移 | 宕源/宕目标/重复确认无双写或双活体 |
| W9.3 | W5.5、W7 | 长期运行/实例清理/时钟/重排恢复 | 资源不泄漏，经济/生命状态不被回退 |
| W9.4 | W9.3 | 备份、升级、回退、故障点重放 | 一份真实备份在空目录恢复全部已提交状态 |
| W10.1 | W0–W9 | V6：锁依赖、独立干净构建与打包 | `build/test:*/package`有真实实现，邻仓库不在场也通过 |
| W10.2 | W10.1 | 正式包原版浏览器全流程回归 | 不是只测开发fixture；身份/战斗/经济/迁移/特殊模式通过 |
| W10.3 | W10.2 | 发布说明、差异/覆盖/容量/恢复报告 | 原件身份、适配、数据与存档版本齐全，全部已知边界可见 |

## 每项工作的结束模板

```text
任务ID / server revision / client hash / data hash
已实现行为：具体触发 → 权威变化 → 原件最终消费
验证命令与退出码：
报告/fixture/最终画面：
已证实值与本地暂定值：
剩余未知/冲突、最小下一实验：
下一任务及其前置是否已满足：
```
