# 00 · 当前版本、证据基线和缺口

## 0.1 已落盘的固定输入

| 输入 | 本次可确认事实 | 使用边界 |
| --- | --- | --- |
| 官方入口与静态原件 | 2026-11-30 09:57:23+08:00 附近，正常浏览器实际加载 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`；JS 126,021 bytes，Wasm 9,409,820 bytes | build 的发布日期未知；不能用采集日期代替发布日期 |
| [原件清单](../reference/client-manifest.json) | URL、大小、SHA-256；JS/Wasm、字体、HTML 和图标已保存 | `index.remote.html` 是浏览器公开响应文本；不是 HTTP wire capture |
| [静态结构](../reference/2026-11-30/analysis/wasm-layout.json) | Wasm v1；361 imports、46 exports、6,528 个内部函数、3,659 个 data segments；WABT 1.0.42 验证有效 | stripped Wasm 无 debug name；函数号只对此哈希成立，WAT 不是作者源码 |
| [嵌入资源表](../reference/2026-11-30/analysis/embedded-files.json) | 252 原件内嵌文件、3,800,606 bytes：29 maps、85 i18n、137 tiles、1 m28n 配置 | 文件存在不代表当前可进入；历史/占位资源也保留 |
| [原件目录导出](../reference/2026-11-30/exports/provenance.json) | 本地原件导出 118 petal、73 mob、96 talent 记录（怪物登记 ID 为 1..84，Crystal 计入；57 为调试用 Target Dummy，导出缺 10 个）；id/sid、tooltip、部分 drops/cost/deps/flags 已可直接使用为调查输入 | 这些是客户端数据；不自动证明服务器运算、缺省继承、ID wire 用法或合法获得方式 |
| [文本候选](../reference/2026-11-30/analysis/catalog-candidates.json) | 23 maps、84 mob names、120 petal names、10 rarity names、113 talent names | 含模板、部件、别名；不能当实体/天赋的实际数量 |
| [线上发现响应](../reference/2026-11-30/evidence/discovery-green.json) | 实际 XHR GET `https://api.n.m28.io/endpoint/florrio-map-0-green/findEach/` 为 200；`servers` 按 region 分组，条目含 `id/ipv4/ipv6` | 本次仅一个 endpoint 的公开样本；服务器 ID/IP 会变，不写成运行时常量 |
| [预览实测](../reference/2026-11-30/evidence/local-preview-summary.json) | `localhost` 下原件 `calledRun=true`、Canvas 1864×869、字体就绪，显示原版登录画面 | 未提供本地访客鉴权/世界服；不是可玩服务端 |

本次正常浏览器线上点击 guest 后持续 Connecting，未完成教程、移动、制作、掉落、传送、社交或特殊模式的运行时采集。自动化浏览器另遇 Cloudflare 页面；两个失败均不等于这些功能不存在。仓库没有声称恢复当前 opcode 或隐藏服务端数值。

## 0.2 从原件直接得到的重要区别

1. `_main` 对主机名的入口比较位于 Wasm `$3308`，字符串地址 78567=`florr.io`、78576=`m28.io`、67283=`localhost`。`127.0.0.1` 页面会初始化 Emscripten，却不启动正常游戏入口；直接使用 `localhost`，无需修改原件。
2. 当前 JS 的 WebSocket 构造桥为 ASM_CONST `4401942`，发送为 `4402965`，消息队列读取为 `4403102`。这些是 **JS/Wasm 桥的位置，不是网络 opcode**。详见 [js-bridges.json](../reference/2026-11-30/analysis/js-bridges.json)。
3. 当前目录导出：`_Util_GetPetals` → Wasm `_f` / `$5670`，`_Util_GetMobs` → `Zf` / `$5672`，`_Util_GetTalents` → `$f` / `$5668`。花瓣 id 1..118；怪物导出 id 1..83 有缺号；天赋 id 7..111 有缺号。必须保留缺号，不重新按列表下标编号。
4. `m28n.json` 的 matrix 有 map-0..map-9：Garden/Training Grounds/Crystal Room 共用 map-0；Desert、Ocean、Jungle、Ant Hell、Hel、Sewers、Factory、Pyramid、Rift 主区分别有路由标签。实际请求添加的 `-green` 仍需追踪构造规则。
5. 29 份地图中有 a/b、battle_royale、pvp1..3 等疑似历史/占位内容；没有 `maps/pyramid.tmj`。资源表包含 `br/sewers.tmj`，名称表未列该显示名；`br/hel` 则同时在配置和文本出现。分别调查，不能依据 wiki 固定“20 张图”。
6. Garden 实际地图为 121×121 tiles、tile size 512；包含 40+1 个 `spawn_mobs` 对象、20 个 `checkpoint`、7 个 `warp`、`shortcut`、`disable_petals`、`rift_location`。这证明属性与几何在原件中，尚不能证明其服务器解释与坐标换算。
7. Crystal Room 的原件属性含 `instanced=true`、`force_player_collisions=true`，一个 crystal spawn 的 `force_rarity=7`。这些字段原样保存，稀有度数值含义与 NPC/实例规则还需对应消费路径。
8. 稀有度文本为 Common、Unusual、Rare、Epic、Legendary、Mythic、Ultra、Super、Eternal、Unique；并非旧 Wave 六档。`{}` 不能解释成“该档数值为零”或“全部可获得”。
9. Assembler 导出函数存在，但此次只返回占位字符串；配方矩阵还没取得。存在函数名不等于其功能数据已恢复。

## 0.3 证据分类与每条规则的登记格式

使用 `OFFICIAL-LIVE`（线上运行时）、`CLIENT-STATIC`（当前哈希原件）、`CLIENT-RUNTIME`（隔离本地原件执行）、`WIKI-CANDIDATE`（社区线索）、`HYPOTHESIS`（推断）、`LOCAL-CHOICE`（工程/暂定复刻参数）。类型和置信度分开；客户端 tooltip 能证实显示数值，不能单独证实碰撞结算。

后续建立 `data/evidence/rules.jsonl`，每条至少：

```json
{"id":"RULE-...","build":"b7216fcf...","subject":"petal/basic/rare","field":"damage","value":null,"unit":null,"evidenceKind":"HYPOTHESIS","source":{"file":"...","offset":null,"function":null,"case":null},"consumer":null,"status":"unknown","contradictions":[],"verificationCases":[]}
```

同一字段有冲突时保留全部候选及时间范围。隐藏参数不填 0；不得把工程 tick、AOI 距离、容限、随机种子标为官方常量。每个正式数据值可追到文件偏移/导出字段/场景记录，不只放一条 wiki 首页链接。

## 0.4 下一轮采集清单

按下面顺序，每次只改变一个输入。每条记录 build、初始档案状态、操作、相对时间、HTTP/WS 方向、包长、屏幕、原件读取位置、后端预期副作用和结束条件。

| 采集包 | 操作序列 | 产物及关闭条件 |
| --- | --- | --- |
| CAP-01 发现/识别 | 新本地档 → guest → 发现 → WS open → 第一帧；已有档再做一次 | endpoint/URL 构造、握手双方字节及连接状态图；排除 Connecting 原因 |
| CAP-02 基础世界 | 首次教程/完成教程档分别入局；静止、四方向、瞄准、攻击/防御、离场 | 控制引用、地图/相机字段、输入单位、快照/ACK/增量的消费证据 |
| CAP-03 生命与恢复 | 被击中、花瓣破损与回充、阵亡、继续、检查点复活、重开连接 | Life/handle 更新、受击/死亡事件、复活条件与时序，旧输入失效 |
| CAP-04 经济 | 单次和批量制作、成功/失败、装备交换、吸收、天赋分配/重置 | 请求号、返回结果、实际库存/XP/TP差量、重连后相同状态 |
| CAP-05 地图 | Training→Garden；每条静态 warp；实例进出；传送中断线 | 有向地图边、目的地、过渡/路由流程、失败回退与持久标记 |
| CAP-06 多人 | 两人和四人小队、邀请、退出、同怪贡献、不同地图/同图重连 | 席位/奖励共享、队员装备和地图字段、组队边界 |
| CAP-07 高阶 | NPC、Hel、Pyramid、Crystal Room、Rift、挑战、公会 | 各界面动作完整协议表；无法进入的条件先登记，不编造测试通过 |

先解决正常进入的网络环境/服务选择；不要用修改客户端把拒绝/错误消息吞掉来“通过”采集。自己的浏览器档案与本地开发档隔离；固定 fixture 使用可重放的本地身份，不把原服账户凭证复制进仓库。

## 0.5 尚未解决的关键问题

| ID | 未知项 | 下一步最小实验 | 阻塞 |
| --- | --- | --- | --- |
| U01 | 当前握手、包变换、序号、opcode、实体布局 | 从当前桥追到发送/解码函数并配对 CAP-01/02 | W1 |
| U02 | 导出字段的继承、默认值和动态 tooltip 规则 | 逐 rarity 比较原件消费者/tooltip；明确 absent/false/0/{} | W4/W5 |
| U03 | 当前玩家输入、坐标、物理和 tick/发布单位 | 采静止/直线/角度/碰撞，比较时间与原件读取 | W2/W8 |
| U04 | Pyramid/动态地图生成和同步 | 追无本地 tmj 的地图消息、seed/布局下发及重排流程 | W7 |
| U05 | 制作/失败损耗/保底、概率和等级公式 | 当前消费者+有界重复样本；不用旧 Wave RNG | W5/W8 |
| U06 | 检查点次数、救援、死亡/复活与转移保护 | 固定档案反复越界、死亡、队友救援，记录真实状态 | W3/W7 |
| U07 | 特殊模式、NPC经济、公会、挑战的完整契约 | CAP-07；Assembler 占位返回不能作为替代数据 | W6/W7 |
| U08 | 官方服务器隐藏 AI/生态/奖励实现 | 数据可见项先复用；不可见参数逐条实测校准 | W4/W8 |

wiki 的具体冲突和检索日期见 [研究附件](research/wiki-rules-and-gaps.md) 与 [32 项来源登记](../reference/wiki-sources.json)。例如制作概率、Pyramid 周期、Assembler 配方和天赋比例不能通过选择“看起来合理”的一个值来关闭。
