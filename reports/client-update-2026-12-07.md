# florr.io 客户端更新与服务端迁移，2026-12-07

服务端已从 `4b854d78ea869acd61008ade02181ecdd4f72866` 迁移到本次线上观测的
`c9b02d71bd011d0b9e33907249e177901f06351b`。当前应用已切换原始客户端资源、协议规格、
生成的 C++ 绑定、录制解析器及运行时诊断布局。现有应用契约的兼容验证通过，修改尚未提交或部署。

官网原始 HTTP 响应及页面版本变量观测于 **2026-12-07 12:44:38（Asia/Shanghai）**，
即 `2026-12-07T04:44:38.319Z`；这是观测时间，官方发布日期未知。
原响应保存在 `reference/c9b02d71/index.remote.html`，采集信息见
[HTTP 记录](../reference/c9b02d71/evidence/client-update/homepage-response.json) 和
[浏览器版本记录](../reference/c9b02d71/evidence/client-update/browser-observation.json)。

| 身份 | SHA-256 |
| --- | --- |
| 原始 client.js，133698 bytes | `d3a7f7633907b6e86a19f1c36924ce6c4d106b8497cf7180b888ae956d3cacc2` |
| 原始 client.wasm，9772706 bytes | `e6378379734262f2f264a5174fb98682aad96ae79ee98b687af23cd353e4b079` |
| 当前 289 项资源 manifest | `b9b499f4b86b516eb1db88d73599c018b9acb98a7c0a4e5f14310f5deb573a3e` |
| 当前协议规格 | `a709c54db3b3bcb8ee07db6b0487b7c7d3cd642a8e2c0ca602885b42922f22b5` |

原 JS/Wasm 保持下载原字节。应用的派生 JS 只有既有的 HTTP 服务发现、WebSocket URL
两处本地网络转接；没有新增客户端画面或替代原生解码器，见
[适配审计](../docs/client-adaptations.json)。历史四个构建的规格及八个原始 JS/Wasm
共 12 个文件的身份仍与[迁移前记录](../reference/c9b02d71/evidence/client-update/baseline-identities.json)一致。

通信协议发生了以下实质变化，不能仅替换 build hash 或命令编号：

| 项目 | 旧版 4b854d78 | 新版 c9b02d71 |
| --- | --- | --- |
| PRNG multiplier / increment / modulus | 103612 / 917 / 2147483520 | 106321 / 966 / 2147483513 |
| 客户端 TX / RX 初值 | 299494786 / 4272011393 | 1556856457 / 1234405768 |
| C→S / S→C permutation seed | 3627110015 / 3949560704 | 589504390 / 911955079 |
| C→S / S→C 置换次数 | next % 7 + 1 / next % 3 + 1 | next % 14 + 1 / 恒为 1，仍消耗一次 PRNG |
| 正文循环 key / 每个非保留帧推进次数 | 5 bytes / 6 次 | 4 bytes / 5 次 |
| 应用层 typed `I` 固定 u32 | 原值 little-endian | ROTL17 后 little-endian；读取 ROTR17 |
| 删除列表后的实体前 reserved 字节 | 1 | 2 |
| 空实体块的 blockBytes | 7 | 8 |
| entity header XOR / full / arriving | 226 / 1 / 8 | 243 / 32 / 64 |
| skip component list / mask / extended | 2 / 64 / 32 | 1 / 8 / 4 |
| 最小 full 几何组件 / mask | [1,4] / 9 | [1,6] / 33 |
| 最小 full 成员顺序 | flags, radius, parent, x, y, angle | radius, flags, y, parent, angle, x |
| Ready / input / nickname 请求 | 73 / 7 / 19 | 36 / 83 / 25 |
| identity / profile / notice 消息 | 66 / 39 / 78 | 99 / 34 / 13 |
| name / name_metadata 字段 | 54 / 53 | 92 / 93 |

内层可靠消息的 256 字节 XOR key 也已重提取，SHA-256 为
`ab9c792f5365b4c555808a17116c89b627bfc67ebbb1a6c1c263045848fff111`。
外层握手、世界帧和可靠帧 opcode 保持原编号。完整的 28 项客户端请求、15 项应用服务端路由、
47 个命名字段和 21 个组件映射以[当前规格](../protocol/builds/c9b02d71.json)为准；
其中 19 个组件编号改变。C++、JS 工具和 Python 录制解析器共用版本规格，历史规格保留原字节。

固定 u32 的旋转覆盖实体句柄、删除句柄、follow/owner/attachment/segment/slot 引用、
hit/combat 参数，以及非句柄的 u32 状态和 renderer 遥测。组件 bitmask 的原始四字节、物理长度、
压缩长度、varuint、u16 及浮点位模式均不旋转。例如逻辑句柄 32769 的线上四字节为
`01 00 02 00`，逻辑 `0x12345678` 为 `68 24 f0 ac`。
新增的 wire Reader/Writer 将 typed u32 与原始数据区分；Writer 的链式方法保留派生类型，
避免 `.varuint().u32()` 绕过编码。非句柄原命令 87 的五组执行样本也验证了此规则，见
[整数审计](../reference/c9b02d71/evidence/protocol/fixed-integer-audit.json)。

本版实体块精确顺序如下，方括号中的内容全部计入 blockBytes：

```text
world opcode, epoch, tick, input ACK, blockBytes,
[ deletionCount, reserved(1), rotated deletedHandles,
  reserved(2), entityRecords, zeroHandle(4) ],
trailer(2), embedded commands, command terminator and tail
```

删除列表前的一个 reserved 字节仍存在，新增的是列表之后的一字节；它与零句柄后、块外的两个
trailer 字节是不同边界。少写这一字节会让原客户端把实体记录错位读取，停在 Connecting。
本次保留了[错误布局的真实 CDP 断点](../reference/c9b02d71/evidence/runtime/browser-reader-misalignment.json.gz)
及[修复后的断点](../reference/c9b02d71/evidence/runtime/browser-reader-aligned.json.gz)。
[原世界 reader 执行样本](../reference/c9b02d71/evidence/protocol/world-runtime-samples.json)
还用非零删除列表及不同的 padding 值验证了边界，同时检查 full geometry、parent 引用、
view、昵称和地图字段的实际存储。

账户档案内部仍为 version 12，input 的按钮 varuint、方向 f32、距离 f32、控制 u8、zoom f32
结构保持不变。原账户 reader 完整消费 1476 字节测试档案；原命令消费者验证了 15 条应用路由、
连续 15 条命令链和 288 条原生事件链。命令边界探针不执行所有 UI 副作用，实际 UI 验收另外记录，见
[原件执行结果](../reference/c9b02d71/evidence/protocol/protocol-runtime-samples.json)。

`warp_start=0` 是原 dispatcher default transition 分支经执行确认的兼容 alias。
0、1、2 及 ≥101 均可进入同一分支，不能据此宣称官方唯一编号为 0。
当前原生分发清单共有 38 个消费者分支：15 个应用实现、15 个仅确认解析边界、8 个 opaque。
未知分支仍停止解析；只接受独立核验过的 full geometry mask 33，其他 compound full mask
明确拒绝。现有服务端使用最小 full 几何记录，再发送已支持的 sparse 字段。详见
[分发清单](../protocol/inventory/c9b02d71.json) 和[协议文档](../docs/protocol/transport.md)。

运行时适配重新定位了原 JS 桥、内存/表导出、分配释放函数、ECS 集合、renderer 与诊断字段。
静态审计覆盖 32 个全局地址、22 个函数及 30 个投影目标；transform parent 实体指针为偏移 16，
偏移 24 是引用链表成员。56 个基础等级与 200 个 XP 等级、398 个边界值由原函数复核。
Fly 原生绘制从旧版稀有度比例改为 `wireRadius / 17.5`，45 组组合验证通过；保留服务端物理半径，
由新客户端自己的 renderer 处理显示。证据见
[运行时布局](../reference/c9b02d71/evidence/runtime/runtime-layout.json)、
[等级数据](../reference/c9b02d71/evidence/runtime/player-level-stats.json) 和
[Fly 绘制结果](../reference/c9b02d71/evidence/runtime/fly-render.json)。

内容对比使用原件逐字节比较和原 utility exports 重复执行，没有以同级项目作为基准。
266 项内嵌资源中 251 项相同，29 张地图、tiles 和 m28n.json 均不变；73 个怪物和 96 个天赋
导出不变。15 个本地化文件调整了鼠标/触摸教程、AirAura 描述及日文 UI。
118 个花瓣的唯一导出差异是 Air（ID 48）rarity 8/Eternal 新增无参数 `AirAura` tooltip，
rarity 9 空记录继续继承。花朵半径数值保持不变，详见
[逐项比较](../reference/c9b02d71/evidence/content-update/content-comparison.json)。

AirAura 的“影响周围花朵”文案没有提供作用范围、目标、队伍、叠加或刷新规则。
已保留新导出元数据及现有 Air 自身体积逻辑，**尚未实现无法从现有证据确定的服务端光环规则**。
早于本次更新的本地英文、中文维基也不能补足这些参数，见
[AirAura 审计](../reference/c9b02d71/evidence/content-update/air-aura-audit.json)。

实际验证结果如下。所有归档均保留真实结果及 SHA-256，入口为
[证据索引](../reference/c9b02d71/evidence/client-update/validation/index.json)。

| 验证 | 结果 | 原始记录 |
| --- | --- | --- |
| 当前原始资源 | 289 项通过 | [日志](../reference/c9b02d71/evidence/client-update/reference-final.log) |
| 协议生成一致性 | 5 个 build 通过 | [日志](../reference/c9b02d71/evidence/client-update/protocol-final.log) |
| 原件 codec | 500 个样本：476 个合法输出及状态完全匹配，24 个按本地策略拒绝 | [fixture](../docs/protocol/fixtures/codec-original.json) |
| JS 单元测试 | 40/40 | [日志](../reference/c9b02d71/evidence/client-update/unit-final.log) |
| 录制协议解析 | 84/84 | [日志](../reference/c9b02d71/evidence/client-update/recording-final.log) |
| 原生服务端测试 | 25/25 | [日志](../reference/c9b02d71/evidence/client-update/native-final.log) |
| 地图测试 | 4+7 项通过 | [日志](../reference/c9b02d71/evidence/client-update/maps-final.log) |
| recorder 单元测试 | 5/5 | [日志](../reference/c9b02d71/evidence/client-update/recorder-final.log) |
| 独立源码导出、构建、启动 | 通过；独立环境 25/25，无同级项目依赖，生产 binary 无 dev route | [报告](../reference/c9b02d71/evidence/client-update/validation/standalone/report.json) |
| 完整原客户端浏览器首轮 | 42/43，通过项含 8 张地图、21 条跨图边、恢复和世界重建 | [真实首轮报告](../reference/c9b02d71/evidence/client-update/validation/browser/report.json) |
| 蒲公英专项复测 | 1/1；正常发射及死亡爆发均通过 | [复测报告](../reference/c9b02d71/evidence/client-update/validation/dandelion/report.json) |
| 昵称、表情、装饰、装备与合成、天赋、Passkey | 各专项通过 | [汇总 JSON](client-update-2026-12-07.json) |
| recorder 真实浏览器 | 488 帧、244 条 API 消息、2 段视频、TAR、中断恢复及自动录制通过 | [报告](../reference/c9b02d71/evidence/client-update/validation/recorder/report.json) |

浏览器首轮唯一失败是蒲公英测试在死亡爆发后仍要求花朵保持接近后的坐标，而种子已造成真实击退。
已改为检查接触前记录的接近位置和接触后实时攻击状态，保留原句柄、父引用解除、死亡爆发和投射物
移动等检查；专门复测通过。最终 43 个不同浏览器场景全部获得通过结果，**不是一次连续 43/43**。
[首轮失败状态](../reference/c9b02d71/evidence/client-update/validation/dandelion/initial-failure.json.gz)
和[复测完整状态](../reference/c9b02d71/evidence/client-update/validation/dandelion/state.json.gz)均保留。

原始浏览器报告里的 releaseStatus 是进程启动时读到的 `validation-in-progress` 元数据快照，
没有为使其显示通过而改写。当前验收状态由实际 case 结果及明确记录的复测合成，发布索引已更新为
`validated-with-targeted-rerun`。证据索引中的源码哈希表示归档时的最终工作区；首轮测试早于
蒲公英断言时机修正及注释清理，这两项收尾修改没有改变生产协议行为。

本次验收覆盖当前应用已实现的服务端功能和上述原客户端场景；本地开发 fixture、
原函数边界探针不证明官方全部玩法等价。Assembler 仍为占位结果，drop-chance ABI 尚未恢复；
未实现分支和 AirAura 的不确定项继续明确保留。完整的机器可读差异、校验和与验收路径见
[迁移 JSON](client-update-2026-12-07.json)。
