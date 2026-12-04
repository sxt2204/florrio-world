# 00 · 当前版本、证据基线和缺口

## 0.1 当前固定输入

当前应用使用 2026-12-04（Asia/Shanghai）线上观察到的 build `367f7f58cf1d58cdab9c5375804f83d84adb471f`。观察日期不代表官方发布日期。旧基线 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3` 及旧录像保持独立版本。

| 输入 | 可确认事实 | 使用边界 |
| --- | --- | --- |
| [原件清单](../reference/client-manifest.json) | 当前快照 [reference/2026-12-04](../reference/2026-12-04/README.md)；JS 129,015 bytes，WASM 9,835,691 bytes；289 项清单有大小与 SHA-256 | 本次未取得可保留的公开 HTML，不生成 index.remote.html |
| [静态结构](../reference/2026-12-04/analysis/wasm-layout.json) | WASM v1，362 imports，6,839 个内部函数；完整 WAT 无损 gzip 归档 | stripped WASM 的函数号和地址只适用于对应哈希；WAT 不是作者源码 |
| [嵌入资源](../reference/2026-12-04/analysis/embedded-files.json) | 266 个内嵌文件，包括 29 份地图；新增 14 个 zh_TW 文本 | 存在不代表线上已启用；历史及占位资源保留 |
| [原件目录导出](../reference/2026-12-04/exports/provenance.json) | 118 petals、73 mobs、96 talents，三份 JSONL 与旧版逐字节相同；应用仍登记 83 个非调试 mob ID | 导出不自动证明服务器结算、稀有度继承或合法获取方式 |
| 地图与等级 | 29 份地图解析语义、41 条传送引用和已核验经验阈值与旧版一致 | 不能扩展成所有玩法或隐藏服务端参数没有变化 |
| [版本比较与迁移](../reports/client-update-2026-12-04.md) | codec、可靠 key、双向命令、44 个已使用字段、full transform 顺序和 profile v12 已恢复并接入 | 未使用字段和完整 Passkey 认证不属于已恢复协议 |
| [证据归档索引](../reference/2026-12-04/evidence/archive-inventory.json) | 新原件沿用旧快照结构；比较、候选和失败分析保留原相对目录，部分大文件 gzip | 初始同构匹配不是最终语义证据；八字段纠正优先于候选表 |

当前常量入口为 `server/wire/protocol.hpp`，浏览器工具使用 `tools/client/protocol.mjs`，只读诊断的内部地址使用 `tools/client/runtime-layout.mjs`。可靠 command、transport opcode、entity field/component 和 profile tag 属于不同命名空间。

## 0.2 原件对接边界

原版 WASM 和原生 UI 保持不变，运行 JS 仅在已审计的 XHR 和 WebSocket 两处构造桥改写本地 URL。当前 WebSocket 构造桥为 ASM_CONST `4553018`；这是 JS/WASM 桥位置，不是网络 opcode。`localhost` 是原件允许的主机名，直接使用 `127.0.0.1` 不会进入正常游戏入口。

profile 从 version 11 升到 12，progress 后四个 packed bool 仍共用一个字节。新增 hasPasskey 如实为 false。Passkey 暂不支持；已知空 challenge 正确定界、ACK 并发原生 notice，高等级访客保留原件自带倒计时与 Skip。不得伪造关联状态或新增界面。

本地服务已经实现的玩法范围见 [README](../README.md) 与 [实施记录](08-execution-backlog.md)。本地真实浏览器验证证明当前服务与原件消费者的兼容性，不证明官方服务端算法。当前版本的实际验证状态以 [迁移报告 JSON](../reports/client-update-2026-12-04.json) 为准；旧验收仍归属旧 build。

## 0.3 证据优先级和分类

不确定的玩法先查当前原始 WASM 提取物，再查 `reference/wiki/en`，最后查 `reference/wiki/zh`。不使用标为过时或非 florr.io 本体的维基内容；`data/local/recording` 的录制画面及 WebSocket 帧也是权威调查输入。相邻项目只可作为实现参考。

证据分类为 OFFICIAL-LIVE（线上运行时）、CLIENT-STATIC（指定哈希原件）、CLIENT-RUNTIME（隔离本地原件执行）、WIKI-CANDIDATE（社区线索）、HYPOTHESIS（推断）、LOCAL-CHOICE（工程或暂定复刻参数）。分类与置信度分开；tooltip 只能证明客户端显示值，不能单独证明结算。

规则至少记录 build、subject、field、value、unit、evidenceKind、source（路径、偏移／函数／case）、consumer、status、contradictions、verificationCases。缺失值保留 unknown，不填 0；工程 tick、AOI 距离、容差、随机种子不能标为官方常量。有冲突时保留各版本及其时间范围。

## 0.4 后续仍需采集

| 范围 | 下一步最小证据 |
| --- | --- |
| 官方服务器行为 | 独立采集移动、碰撞、战斗、生态与奖励的控制变量记录，校准本地规则 |
| 数据继承和缺省值 | 按 rarity 追踪原件消费者，区别 absent、false、0、{} |
| 经济 | 官方制作概率、损耗、保底和特殊配方；Assembler 导出仍只有占位文本 |
| 地图和生命 | 检查点次数、救援保护、附属实例；Pyramid 无嵌入 TMJ，动态布局未恢复 |
| 多人和特殊系统 | 队伍、NPC、公会、挑战、Hel、Rift 等完整请求与状态边界 |
| 认证 | Passkey 凭据提交、挑战验证与持久化暂不实现，不将已恢复的少数命令视作完整认证规范 |

每次采集记录 build、初始档案、操作与相对时间、HTTP/WS 方向及包长、屏幕、原件读取位置、预期副作用和结束条件。官方账户与本地 fixture 隔离，不将真实凭据加入仓库。

原始 2026-11-30 立项调查说明完整保存在 [历史文档](../reference/2026-12-04/evidence/client-update/baseline-docs/goals/00-current-version-and-evidence.md)，其中“未恢复握手／不可玩”等表述属于当时状态。维基冲突见 [研究附件](research/wiki-rules-and-gaps.md) 与 [来源登记](../reference/wiki-sources.json)。
