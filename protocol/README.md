# 客户端协议版本层

`builds/*.json` 是 codec、可靠消息密钥、命令号、实体字段、组件/header、profile 固定宽度及完整几何布局的唯一版本定义。`data/client.json` 的 `build` 选择应用版本；录像解码按每段连接的 build 选择，不跟随应用版本猜测。

| 调用方 | 独立实现 | 版本事实来源 |
| --- | --- | --- |
| C++ 服务端 | `server/wire/` | 由 `tools/protocol/generate.mjs` 生成 `protocol.hpp` |
| JS 适配器与诊断 | `tools/client/protocol.mjs` | `tools/protocol/spec.mjs` 加载并验证 JSON |
| Python 录像解码 | `tools/recording/versions.py` | 同一 JSON 的不可变 `BuildSpec` 视图 |

版本文件以完整 build hash 的前 8 个小写十六进制字符命名，与 `reference/<build前缀>/` 对应；`snapshotDate` 只记录观测日期，同一天可以有多个 build。当前注册 `b7216fcf`、`367f7f58`、`8446a535`、`4b854d78`、`c9b02d71` 五个 build，应用选择 `c9b02d71`。服务端仅接受应用选中的 build；旧版本仍用于历史录像。每个物理 WebSocket 都有独立 codec 状态。缺失握手的录像需要显式指定 build，未知命令没有可猜测的通用长度，解码器保留剩余 opaque tail 后停止。

## 业务调用边界

应用通过 `server/wire/` 的语义 helper 生成或读取消息。游戏模拟层不包含协议头文件。

`SparseEntity` 在 `entity_record.hpp` 中统一处理字段排序、差分 tag、头部和终止符。投影 helper 按名称提供字段，不假设 ID 的大小关系。`FullGeometry` 的成员顺序由版本定义驱动。可靠消息的双向 XOR 统一由 `reliable.hpp` 实现，profile/equipment/talent 宽度来自版本定义。

`c9b02d71` 的应用层固定 `u32` 在写入小端字节前左旋17位，读取后右旋17位，涵盖实体句柄、引用及 typed-I 状态和遥测。浮点位模式、原始组件 bitmask、物理压缩长度保持原始字节；varuint 也不旋转。规则来自 `fixedInteger.u32DecodeRotateRight`，历史版本缺省0，`core/bytes.hpp` 始终处理原始字节。

owner 与 attachment 在 `4b854d78` 为 owner102/attachment101，`c9b02d71` 改为 owner99/attachment98。修正版本定义后，公共编码器自动调整字段顺序，投射物和蛛网的调用处继续使用相同语义 helper。

字符串槽位也需要按实际消费者映射。`4b854d78` 的 HUD 从 name 组件+24读取主名；`c9b02d71` 改读+12，对应 `name=92`、`name_metadata=93`。只按旧存储位置匹配会把永久昵称送到备用槽位。原件对照与实际 HUD 验证见 `reference/c9b02d71/evidence/client-update/nickname-hud.json`。

快照实体终止符后的跳过长度由 `transport.snapshot_trailer_bytes` 控制。`4b854d78` 与 `c9b02d71` 均为2字节，历史三个版本缺省为1字节；缺省只在规格加载和绑定生成时补充，不重写历史 JSON。这些字节位于 `blockBytes` 之外，必须在读取嵌入命令前跳过。

删除句柄后的间隔另由 `transport.snapshot_entity_prefix_bytes` 控制：新版为2，历史缺省1。完整块结构是 `deletionCount + reserved1 + deletedHandles + reserved2 + entityRecords + zeroHandle`；这些字节全部计入 `blockBytes`，空块长度为8。漏掉新增间隔会让原客户端从第二个句柄字节开始读取，持续停在 Connecting。原函数执行及真实浏览器断点证据见 `reference/c9b02d71/evidence/protocol/world-runtime-samples.json` 与 `reference/c9b02d71/evidence/runtime/browser-reader-aligned.json.gz`。

各消息的专用 payload 逻辑仍位于 `server/wire/`，其边界模式同时记录在版本 JSON 中供录像读取。JSON 无法代替对新 wire 语义的原件验证：如果未来出现新 payload 类型或组件 schema，应在这一层增加有界实现和原件样本，应用与模拟继续调用语义接口。历史复杂 full 读取器保留明确的 build 分支；`c9b02d71` 只接受已审计的 radius1/transform6 基础布局 `0x21`，顺序为 radius、flags、y、parent、angle、x。其他 compound mask 明确拒绝，不套用旧版 schema。

## 升级步骤

1. 归档新原件，提取 codec、密钥、命令、字段类型、消费者语义、header/components 和 full 顺序。以原 Wasm 执行样本与有界指令证据确认，不按相似内存 offset 猜测。
2. 新增 `builds/<build前8字符>.json`，保留旧文件。完成适配后更新 `data/client.json` 选择，执行 `npm run protocol:generate`。JS/Python 自动读取新定义，C++ 绑定由生成器更新。
3. 若 payload 或组件语义变化，在 `server/wire/` 和录像的对应有界读取器中实现；保持上层 helper 的语义。原件的 JS 网络桥和运行时 observer 布局分别由 `tools/client/adapt.mjs`、`runtime-layout.mjs` 管理，并按新原件重新确认。
4. 运行 `npm run protocol:check`、`npm run test:unit`、`npm run test:recording`、`npm run test:wire`，再用原客户端做实际浏览器联调。生成文件过期、重复编号、错误组件 mask、非法字段类型或密钥 hash 不符都应使检查失败。

`npm run build` 和直接 CMake 构建都会检查选中版本与生成绑定。没有 Node 的原生构建仍校验选中 build 及源 JSON 的 SHA-256；安装了 Node 时还核对全部 schema 和生成文件的完整内容。独立源码导出包含本目录。

本次原件比较在 `reference/c9b02d71/evidence/content-update/`，协议精确指令和原函数执行样本在 `reference/c9b02d71/evidence/protocol/`；验收索引见 `reports/client-update-2026-12-07.json`。旧版文档原样保存在 `reference/c9b02d71/evidence/client-update/baseline-docs/`。

`inventory/c9b02d71.json` 覆盖原件服务端命令消费者 f2361 的38项登记：15个 `implemented`、15个 `known-boundary`、8个 `opaque`。后两类不加入当前 `serverPayloads`，因此不会让解码器越过不支持的命令。`warp_start=0` 是经原函数执行验证的 default 分支兼容别名；已测试0/1/2/101/255/4660，不能把0称为官方唯一业务命令号。
