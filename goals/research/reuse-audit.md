# 现有项目复用审计与独立架构落地

审计日期：2026-11-30。本文只审计本机源码，不把旧项目实现视为当前官方服规则。主计划负责冻结线上客户端、收集玩法证据和恢复当前协议；本文说明应从哪里取最小可用实现、哪些部分必须重写，以及如何证明新项目真正独立。

## 1. 审计基线和结论

| 项目 | 本次源码基线 | 能证明什么 | 不能证明什么 |
| --- | --- | --- | --- |
| florrio-wave | `2794e500f468b0651903b44047b6666309386d26` | 已建立保留 2022-10-30 原版 JS/Wasm、独立 C++20 权威服、真实浏览器验收的工程范式 | 2022-10-30 的 opcode、字节变换、客户端函数号、内存地址、类型 ID、数值及生命流程不能套到当前客户端 |
| florrio-legacy | `2f90eed945f2222f0f3a836c83dbdbd9863e27bb` | 存在可拆出的数学、空间索引、有界字节操作、实体代际身份、网络和回归工具 | 自制 TS 客户端、FLR2/旧 Worker 协议、旧 World PvP 数据与当前官方客户端没有兼容保证 |
| florrio-world | 开始时仅有 `.git` | 可从零建立独立产品边界，避免隐含依赖 | 本文列出的新服务端目录、脚本和验收用例属于待实施计划，不代表已经存在或通过 |

两个旧仓库均先经 CodeGraph 查询。查询覆盖原件校验、启动适配、网络读取、协议解码、会话权限、实体投影、存档事务/队列、数学与空间索引；没有运行旧项目测试，也没有修改旧项目。本文的文件和符号来自当时磁盘源码，而不是旧文档里可能过时的远程链接。

推荐采用 **wave 的产品边界与工程分层，按需移植 legacy 的通用算法**。先打通当前原版客户端的一条真实连接闭环，再扩展世界规则。不要先复制整个旧引擎，再让新协议迁就旧模型。

## 2. 三类复用和准入条件

- **A：最小工具移植。** 只带入不依赖游戏语义的实现；改命名空间和本地 include 后可独立编译。仍需检验其边界契约。
- **B：拆分后适配。** 值得保留算法或生命周期组织，但其参数、数据模型、线程/顺序或输出格式须重新定义。
- **C：重写；旧代码仅帮助定位问题。** 当前原版客户端和当前规则证据决定契约，不继承旧值。

任何候选都要登记到后续 `docs/reuse-ledger.json`：`sourceRepo`、完整提交 SHA、源文件/符号、复制片段范围、文件 SHA-256、A/B/C、目标文件、保留行为、替换行为、许可证信息、验证用例 ID。移植后运行路径不能读取相邻仓库。

### 2.1 原版资源、启动与浏览器

| 分类 | 精确来源 | 可取内容 | World 的实施要求 |
| --- | --- | --- | --- |
| A/B | wave `tools/reference/verify.mjs`：`identity`、`checkedResource`、`sourceIdentity`、`main` | 文件大小及 SHA-256 双校验；原件与证据/报告关联；输入身份和测试依赖身份 | 用当前抓取清单替换 `resources-20221030.json`、归档脚注断言和历史 fixture；缺一文件、截断、错哈希都必须失败。不要从客户端 URL 中出现的 build 字符串猜完整身份 |
| B | wave `web/resources-20221030.json`、`web/index.html`、`server/net/host.cpp::load` | 必需资源清单、正确 MIME、页面壳、装配时读入白名单资源 | 原始 HTML/JS/Wasm 留只读快照；本地壳与连接适配放 `web/`。当前客户端是否仍是同一启动结构由主调查判断。字体、图标、语言/文本、Worker 和动态资源按实际依赖闭包收集 |
| B | wave `web/local.js::startClient` | 启动前异步恢复本地档案缓存、五秒取消、失败提示和延迟加载原脚本的组织方式 | `cp6_player_id`、`cached_*` 名称、签名格式和缓存权威性全部按当前原件重取证；缓存只作原版显示兼容，服务器数据库为权威。HTTP 恢复失败不能伪造空档覆盖原档 |
| C | wave `web/local.js::adaptWaveClient` | 仅参考“原件不改，运行副本按严格前置条件适配”的机制 | 该函数对 2022-10-30 `$597/$988/$991/$1795` 等函数及固定文件偏移做精确字节补丁，含怪物尺寸、notice、AFK、Ocean tint；**不要复制这些补丁、地址或常量到当前版本**。当前版本优先由宿主/HTTP/WS 配置满足需求；确需补丁时独立记录前后字节、原因和派生哈希 |
| B | wave `tools/reference/lib/wasm-binary.mjs`；`tools/reference/glue.mjs::probeGlue`、`checkDispatch` | ULEB/Wasm 结构处理和隔离的 glue 传输探针设计 | `probeGlue` 的导出名 `Jf/bg`、表槽 `3750`、ASM_CONST 地址等均为旧快照专属。为当前原件重新生成导出/导入/表项清单；研究用 probe 与发布启动壳分开 |
| B | wave `tools/w2/online.mjs::client`；`tools/w3/test-wire.mjs::client` | Playwright 隔离 context，采集 websocket、pageerror、导航、Canvas 文本与截图 | 重建当前布局和交互定位；不要继承固定点击坐标或 `Ready/Wave 3` 标签。Canvas 文本可能是离屏缓存绘制，必须结合最终屏幕、世界状态和原版操作消费确认 |
| B | legacy `tools/lib/identity.mjs::sha256/fileEntries/treeIdentity` | 显式输入树、稳定排序、拒绝符号链接、缺件可追踪的身份计算 | 只移植函数，不带 `BUILD_ENTRIES/NATIVE_BUILD_ENTRIES` 旧清单；新的构建身份要同时包含冻结客户端、连接适配、规则数据、服务器和测试输入 |

### 2.2 网络、协议、会话与发布

| 分类 | 精确来源 | 可取内容 | World 的实施要求 |
| --- | --- | --- | --- |
| B | wave `server/net/host.cpp`：`HostPolicy`、`read_frame`、`publish`、HTTP/WS 生命周期 | Boost.Asio/Beast 承载、二进制消息、分片聚合、有界消息、限流、串行发送、关闭清理 | 与 `/wave/*` 路由、旧发现响应及 `RoomManager` 解耦；当前发现、鉴权、origin、WS 路径、保活和关闭语义重新取证。旧 `max_frame_bytes`、120 帧/秒等是工程配置，不能写成官方数值 |
| C | wave `server/wire/protocol.cpp`：`hello_guest`、`Protocol::receive/greeting/snapshot`、`transform`、`read_reliable_batch` | 解码分层和拒绝畸形包的方法 | 旧 hello/build、permutation、payload key、PRNG 状态、epoch、opcode 和字段布局不得直接复用。每一条当前线上消息须有原始包、解码结果、原件读取路径和独立编码验证 |
| A/B | legacy `engine/include/engine/core/byte_reader.hpp`：`ByteReader/ByteWriter` | LE 定宽整数/浮点与剩余长度接口 | 仅在当前协议确认相同端序时使用。审计发现 legacy `read_varint32` 对第五字节的高位没有 wave `read_varint` 同样的显式限制，不能因名称相同就选它当新协议 parser。字符串 UTF-8、规范编码、读失败游标语义须单独定义 |
| B/C | wave `server/app/client_session.cpp`：`receive`、`drain`、`publish`、`snapshot` | 会话串行命令、可靠序号去重、有界 pending、单连接控制、发布后的 ACK 与生命授权、切换世界时重置投影 | 当前协议若有不同序号/ACK 契约须替换 wire 部分；内部仍区分 `AccountId/ConnectionId/WorldId/PlayerId/LifeId`。死亡、传送、重连、重复旧输入都不能指向新生命 |
| B/C | wave `server/wire/world_projection.hpp/.cpp`：`WorldProjection::build`、`handle` | 每连接 baseline、内部身份到客户端 handle 映射、可见实体增删、显示过渡和事件游标 | 当前实体编码和 mask 全部重建；AOI 与跨世界/区域切换加入清空/重新基线策略。一个玩家离开视野不能从全服模拟删除；延迟动画记录不能参与碰撞或掉落 |
| B | legacy `server/src/net/connection.cpp`、`listener.cpp`；`server/src/room.cpp` | 可作为网络背压、监听、统一房间 tick 的第二份实现参考 | 本报告没有逐函数覆盖这些文件，不宣称其每项行为已审计。移植前按目标符号再做一次 CodeGraph 查询，只取实际需要的部件，避免与 wave 并行维护两套连接模型 |
| C | legacy `engine/src/net/replication_session.cpp` 与自制协议/客户端生成物 | 了解投影与模拟分离的问题域 | 不把旧 FLR2、Worker codec、TS 渲染器或其字段位搬进当前官方客户端适配层 |

### 2.3 模拟、空间索引、目录与持久化

| 分类 | 精确来源 | 可取内容 | World 的实施要求 |
| --- | --- | --- | --- |
| A/B | legacy `engine/include/engine/core/f32.hpp`、`vec2.hpp::Vec2/Vec2d`；wave `server/sim/math.hpp` | 位转换、基础向量、有限数检查和几何函数 | legacy 的位置/半径 f32 与速度/加速度 f64 是旧恢复结果；当前版本重新量测或从原件取证。把精度/取整约定写进规则，不在移植时无意混用 |
| B | legacy `engine/include/engine/core/fixed_step.hpp::FixedStepClock` | 累加器、时间回退和长暂停上限的实现范式 | 旧代码固定 `20Hz/50ms`，不是当前官方时钟证据。新配置把模拟步长、广播间隔、AI 频率、持久化频率分别定义；用可注入时钟做确定性测试 |
| A/B | legacy `engine/include/engine/sim/quadtree.hpp::Aabb/QuadTree` 及 `engine/src/sim/quadtree.cpp` | 插入/更新/删除/压缩/AABB 查询；只返回候选，不改变精确碰撞判定 | 固定世界包围盒适配当前地图分区；对随机/边缘/分节实体逐 tick 与朴素查询比较，证明无漏候选；候选稳定排序要与新服务器伤害裁决约定一致。大地图可按区域拥有独立索引 |
| B | wave `server/sim/entity_pool.hpp::EntityPool` | `{MatchId, slot, generation}` 内部身份、slot 排序和代次拒绝 | 将 MatchId 改成适合长期世界/实例的拥有者 ID；避免把波次 Match 生存期当世界生命周期。与 wire handle 分离，代际回绕和删除后旧引用设明确定义 |
| B | legacy `engine/include/engine/model/entity_pool.hpp::EntityPool` | 代际身份、空闲队列、活动集合 | 旧固定容量、预留槽 0..2、18-bit 代次和“相位内升序实时遍历”具有旧协议/旧模拟语义。不要原封不动套用；优先用较简单的 wave pool 作为起点，只有性能证据需要时再抽取其 bitset 技术 |
| B/C | wave `server/sim/match.cpp`：`queue`、`apply_commands`；legacy `engine/src/sim/{player_motion,movement,combat,petals,effects,passives,targeting}.cpp` | 命令在 tick 边界生效；几何/效果/目标选择分模块；生命权限再次检查 | 当前世界碰撞、敌友、仇恨、召唤、分节、花瓣回充/旋转、状态叠加要按当前证据重新实现。任何同名花瓣/怪物都要独立映射客户端 ID 和行为，不沿用 Wave 稀有度上限或数值 |
| C | wave `server/sim/waves.cpp`、`scenarios.cpp` 与 `server/catalog/generated.hpp` | 仅参考数据驱动与场景测试的组织 | 波次状态机、历史轮换、35 个怪物/45 花瓣、六档稀有度、最高波次存档均不等于当前 World 玩法；不得当新项目内容基线 |
| B | wave `server/store/store.cpp`：`Transaction`、`Statement`、`Store::craft`、`Impl::commit/roll` | RAII 回滚、`BEGIN IMMEDIATE`、请求语义指纹、持久结果、版本检查、注入故障点、凭证独立熵源 | 复制数据库基础设施后重建 schema、目录合法性和请求语义。旧 `kind<=45/rarity<=5`、五材料、失败损耗分布、成功率、Basic 保护都是旧规则；其中失败均匀损耗源码已明确是复刻设定，不可误写成当前官方行为 |
| B | wave `server/app/economy_queue.cpp::EconomyQueue::{submit,run,poll,wait}` | 有界异步持久化队列，工作线程执行，完成回到宿主线程，容量计入未消费完成项 | 数据库确认前不发送成功、不把物品写进公开快照；断线后完成项仍归原账号/操作。每账号串行化并定义背压/关闭排空，避免把有界队列当作无损无限缓冲 |
| C | wave `server/wire/economy_cache.hpp` | 仅参考“服务端产生原客户端可消费显示缓存”的需求 | 当前缓存、签名/校验、排序和图鉴编码必须重建；不要把旧缓存密钥、签名算法和字段名当当前 wire 事实 |

## 3. 建议的 World 独立边界

以下为目标结构，不要求把所有层一次建全。主计划中原件快照的实际目录若不同，以冻结清单为准；同一快照只保留一份权威清单。

```text
reference/                    # 原始客户端、采集身份、公开资料来源；不改原件
web/                          # 本地页面壳、同源资源映射、连接适配；不另写游戏 UI
server/
  core/                       # 数值/时间/身份/有界容器；不引用 wire
  net/                        # HTTP/WS/TLS 接入、限额和发送队列
  wire/<snapshot-id>/          # 当前冻结原件专属 codec、字段、握手、投影
  app/                        # 会话、操作队列、世界路由、控制权限
  world/                      # 长期世界、区域、生态、传送和实例
  sim/                        # 玩家/花瓣/怪物/碰撞/效果；只接类型化命令
  catalog/                    # 版本化内容 ID 映射、规则加载与生成接口
  store/                      # 档案/库存/操作账本/世界检查点/迁移
data/<snapshot-id>/           # 当前版目录/规则、字段证据、地图图结构
tests/{native,wire,browser,scenarios}/
tools/{reference,protocol,catalog,verification,deploy}/
reports/<snapshot-id>/        # 机器可读验收、原件/服务器/规则身份和截图
docs/{reuse-ledger.json,protocol/,rules/}
```

单向依赖：`net → app → sim/world/store`；`app ↔ wire` 仅通过显式 DTO 与命令接口；`wire` 可以读取只读快照及公开档案投影，不能直接改权威库存；`sim/world` 不读取浏览器内存地址、opcode 或客户端缓存。`store` 不暴露 sqlite3 句柄给网络线程。

长期世界需要独立于连接生存。区域/实例拥有实体和随机流；连接拥有 wire 状态、投影 baseline 和权限票据；账号拥有持久档案。四种生存期不共用一个旧 `Match` 对象。跨区域传送与切服是否维持同一 socket，按当前客户端采集决定；内部都按受控迁移处理。

## 4. 可执行移植顺序

每步只引入为下一条客户端闭环必需的模块。步骤完成前不扩大到整套旧实现。

### R0：冻结复用输入

1. 保存上述两个源提交；需要复制时重新核对工作区和具体源文件哈希。
2. 建立 `docs/reuse-ledger.json`，先登记计划候选，不把“候选”写成已移植。
3. World 的源文件使用本仓库路径；禁止 `add_subdirectory(../florrio-wave)`、运行时 `import ../../florrio-legacy/...` 或读取相邻 `node_modules`。
4. 放行：空目录导出的 World 源树中不存在相邻仓库绝对路径和符号链接依赖。

### R1：建立原件验证及最小启动壳

1. 从 `checkedResource` 抽取本地版本，读取主调查产生的当前资源清单。
2. 实现只验证/装配明确清单的入口；保留原始 URL、采集时刻、大小、SHA-256、MIME 和原件角色。
3. 建立本地 HTML/HTTP 壳，提供原版 DOM 所需节点和正确 Wasm/JS/字体 MIME。
4. 浏览器验收只做加载、菜单/连接错误可见、无资源 404、无 Wasm trap 和无额外导航。没有服务端时不要把“加载成功”报告为“原版联机兼容”。
5. 放行：原件任一字节变化都会阻止装配；本地实际请求闭包可离线复现。

### R2：抽取网络和当前握手

1. 从 wave 宿主抽取一个监听器、一个 HTTP 路由表和一个 WS 会话；移除 wave 发现和库存路由。
2. 原始包采集建立当前 hello/首帧/心跳/错误状态夹具后，才编写当前 wire codec。
3. 保持 `ConnectionId` 与账号/访客 ID 独立；首次档案恢复异步完成后再激活控制权限。
4. 放行：当前原版通过真实 socket 完成发现、连接和首次可消费消息；原版接受的截断/分片等边界来自证据，服务器拒绝所有未定义畸形输入并关闭正确连接。

### R3：搭建最小内部世界和 per-socket 投影

1. 取最小数学和 pool；先只有世界/区域、一个玩家、一个 Basic 类花瓣和一个静态测试实体。
2. 借用 wave `WorldProjection` 的身份隔离模式，重写当前记录编码；每连接独立 baseline。
3. 用真实原版移动/攻击/防御输入证明方向、速度单位、半径、血条、动画和实体删除消费正确。
4. 加入第二客户端；验证两者同世界、不同相机与私有档案不会串线。
5. 放行：服务器日志→线上包→原版最终画面可逐项对照；删除/回充/重连无残留实体及错误句柄复用。

### R4：移植存档基础设施，重建当前经济

1. 保留 `Statement/Transaction`、操作语义指纹和有界队列；设计 World schema 与 migration v1。
2. 先做新访客/恢复、库存显示、一个装备操作、一次拾取；每条均在 COMMIT 后发成功。
3. 当前合成、保底、批量/自动、解锁、额外货币/商店等由主调查列出后逐项添加，不沿用旧成功率和失败损耗。
4. 故障点覆盖库存写入前后、COMMIT 前后、结果回发前、断线和重启。重放相同 operation 只能产生一次效果；相同 key 不同参数必须拒绝。
5. 放行：持久化前后、浏览器刷新后、服务重启后的权威总量和原版显示一致。

### R5：长世界与规则覆盖

1. 用新世界图、区域/出生/传送/生态和实例替换波次 Match 生命周期。
2. 按行为族引入花瓣和怪物，每族一组可读模拟样例、当前 wire 投影样例和原版截图。
3. 达到碰撞/AOI 预算瓶颈时接入 quadtree；开关索引的同输入结果必须一致。
4. 依主计划扩展地图、子场景、活动、合作/对抗、聊天/排行榜等已确认当前功能。待证据内容保留明确缺口，不能用旧 Wave 玩法补位。
5. 放行：内容 ID 覆盖表中每个“已实现”项均链接规则、数值来源和至少一条实际行为验收。

### R6：独立打包和回归

1. 创建只含 World 源文件的临时目录，不把相邻仓库、旧 build、旧 node_modules 作为隐含输入。
2. 按锁定依赖重新构建，传入冻结原件目录；生成发布清单以及客户端/适配/规则/服务器各自哈希。
3. 完成至少双客户端真实联机、死亡/复活/传送/重连、经济重放、慢读者、存档恢复和负载预算回归。
4. 正式宿主中禁止测试种子/调档路由；开发构建与正式构建的可用路由和产物身份分别登记。
5. 放行：干净导出目录可构建、启动、加载冻结原件、完成主验收；删除两个相邻仓库的访问权限不影响构建或运行。

## 5. 验收入口与结果格式

现有 wave 的 `package.json` 真实入口有 `build`、`test`、`verify:reference`、`test:wire`、`test:history`、`test:capacity` 和 `test:deploy`，可作为组织参考。本文没有执行它们，也不要求为写计划先运行整个旧项目。

World 后续可设置以下统一入口，**它们是待实现的接口建议，不是现在可直接执行的既有命令**。若主计划采用其它命名，应在实施时统一改名并同步 README，避免文档出现两套入口。

| 建议入口 | 具体工作 | 必须保留的证据 |
| --- | --- | --- |
| `npm run verify:reference` | 哈希/MIME/资源闭包/原版启动探针 | 原件清单、浏览器版本、实际请求与控制台、截图、失败列表 |
| `npm run test:wire` | 当前 codec 黄金包、真实原版连接、增删/ACK/重连/传送 | 原始包及方向/时序、解码 JSON、encoder 对照、已知未知字段 |
| `npm run test:rules` | 固定输入/时钟/种子的模拟与经济场景 | 规则版本、输入、事件流、世界状态摘要和每项规则 ID |
| `npm run test:browser` | 原版实际操作闭环和最终画面 | socket/文档加载数、操作步骤、可见画面与服务器相应状态 |
| `npm run test:recovery` | 事务故障、断线/重启、幂等、档案与世界恢复 | 故障点、COMMIT/operation 记录、重试结果、前后总量 |
| `npm run verify:standalone` | 干净导出构建、依赖/路径检查 | 导出清单、锁文件、构建命令、产物身份和联机 smoke |

报告每条用例包含 `id/status/snapshotSha256/serverRevision/rulesRevision/browserVersion/input/evidence/limitations`。没有证据的行为用 `unknown`；尚未实现用 `todo`；确认不属于当前版本用 `out-of-scope` 并链接依据。不能把 `unknown`、启动成功、静态字符串存在或旧项目测试通过计入当前游戏玩法完成率。

## 6. 最容易误用的旧事实

1. wave `Protocol` 的两个 PRNG 初始状态、permutation/payload key 与 build hello 只对应 2022-10-30；即使当前 JS 仍使用 WebAssembly，也不代表协议继承。
2. 原件文件 SHA 未变只能证明文件保存正确。wave 的 `adaptWaveClient` 仍可能改变实际执行副本；World 报告须同时说明是否有运行适配、适配清单及派生身份。
3. legacy 的 20 Hz、f32/f64 分工、固定实体槽和代次布局是该项目已有选择，不是当前线上服务器的测量结果。
4. 同名花瓣/怪物、相似 Canvas 外观和旧目录顺序不能证明当前客户端 ID 或当前数值。
5. wave 的“复活下一波”“最高波次匹配”“轮换第二模式槽”属于历史波次玩法；当前 World 的出生/死亡/跨图/重连要独立恢复。
6. 服务器本地一次提交、一次广播成功不能证明原版消费了消息；必须观察真实客户端状态与最后屏幕，并确认没有随后的 trap、重载或断线循环。
