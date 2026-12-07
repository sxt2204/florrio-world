# 当前构建的连接与消息契约

本文适用于 2026-12-07 15:00:55（Asia/Shanghai）观测的 `8dc46ade67d906996cddb2913fa0dda2966e98be`，官方发布日期未知。唯一版本事实来源是 `protocol/builds/8dc46ade.json`；C++绑定为生成的 `server/wire/protocol.hpp`，JS/Python读取同一规格。迁移前文档原字节保存在 `reference/8dc46ade/evidence/client-update/baseline-docs/`。

## 物理连接与外层帧

每个 WebSocket binary message 承载一帧，每条物理 socket 独立持有 [codec](codec.md) 的 TX/RX 状态。恢复逻辑会话的新 socket 也从初始状态开始，服务端必须按发送顺序编码。

| 方向 | opcode | 字段 |
| --- | ---: | --- |
| C→S | 48 | build C string、账号token C string、build C string |
| C→S | 49 | 连接token C string，恢复group |
| S→C | 3 | 连接token C string |
| S→C | 5 | epoch varuint，随后为静态XOR可靠命令流 |
| C→S | 1 | epoch varuint，随后为静态XOR可靠请求流 |
| S→C | 1 | epoch、tick、请求ACK、投影blockBytes与世界正文 |
| S→C | 0 | 断开原因varuint，本地协议错误为reason4 |
| C→S | 2 | epoch、tick，世界帧回执 |
| C→S | 4 | epoch、尚未解开静态XOR的首个varuint，可靠帧回执 |

本版外层opcode与c9相同。原接收分发为 `f4258`，可靠发送为 `f2059`，世界消费者为 `f1455`，应用分发为 `f2160`。guest hello要求两个完整build均匹配，拒绝尾随字段。账号token与连接token分开，未知外来账号token不直接成为本地身份；恢复逻辑会话保留共享epoch、请求ACK及可靠序号，每条物理连接仍独立编码。

可靠回执的opaque值不是明文可靠sequence，不能直接用它删除可靠命令。世界回执只证明读到帧头，不证明实体或画面已应用。本地恢复保留原tick与发送顺序，重建baseline前删除可能残留的完整handle；这是本项目恢复实现，不据此推断官方重试策略。

## 内层可靠命令

正文由 `sequence:varuint + command:varuint + payload` 组成，没有通用记录长度。epoch之后的整个正文使用原 Wasm 线性内存 **4416336** 起的256字节key循环XOR，从正文下标0开始，再做外层codec。key SHA-256为 `cbe01bd5dbab289d100292a733c11516e0db9c36465f852302f8d59befac6c4c`，开头 `a0 f5 e7 e7 61 b2 a8 f8`；完整值在规格中。发送、接收、世界恢复XOR均直接引用同一key。

应用层固定u32（规格类型 `I`）继续采用 `wire=ROTL32(value,17)` 后little-endian写入，原件 `ROTR32(read_u32le(),17)`。覆盖实体/删除handle、引用、hit/combat首字段、renderer_state遥测及未命名u32状态。零值保持零；原始component mask、压缩长度、物理边界、varuint及浮点数不旋转。

| S→C命令 | 新ID | payload |
| --- | ---: | --- |
| identity | 33 | 账号token C string |
| profile | 69 | varuint长度+version12账户blob |
| notice | 60 | C string文本+RGB三个u8 |
| pickup_notice | 27 | descriptor+数量varuint |
| settings | 68 | varuint长度+设置blob |
| initialize | 30 | varuint长度+原生初始化blob，本地发空blob |
| craft_result | 66 | 成功u8、来源descriptor、产出量varuint、消耗量varuint |
| warp_start | 78 | 空 |
| warp_end | 20 | 空 |
| lightning_arc | 75 | 四个f32坐标 |
| hit_flash | 83 | typed I handle+强度u8 |
| combat_number | 47 | typed I handle+kind u8+数量f32 |
| passkey_challenge | 40 | blob |
| passkey_unknown | 32 | credential ID blob，本地不发送 |
| passkey_failed | 1 | 空 |

**warp_start现在是明确的78分支。旧版0兼容别名已失效。** 新版0落入读取多个字符串的opaque default分支，不能继续按空载荷发送或忽略。原分发器实际执行已对78与0/98/101的消费差异作出区分。未知命令保留opaque tail后停止；不能猜长度继续扫描。重复sequence也可能消费payload，只抑制部分副作用。

## C→S请求

28项编号与完整payload见规格的 `clientCommands/clientPayloads`。主要为Ready55、input82、initialize16、initialize_reply30、nickname2、renderer_state18、renderer_scale13、chat62、world_loaded4。装备、制作、天赋、设置和Passkey均已重映射；不能与外层opcode、实体field或profile tag混用。

原输入writer为 `f2215`：按钮varuint、方向f32、距离f32、控制u8、zoom f32，payload边界和相对极坐标语义未变。renderer_state的typed I仍旋转17位，本地只消费遥测边界。服务端只ACK连续且完整解析处理的请求，瞬时sequence0不推进累计ACK。

## 世界帧与profile

世界块完整顺序为 `deletionCount + reserved2 + deletedHandles + reserved2 + entityRecords + zeroHandle`。两个独立prefix分别由 `snapshot_deletion_prefix_bytes=2` 和 `snapshot_entity_prefix_bytes=2` 控制，均计入blockBytes；空块长度 **9**。本次前者从1增到2，后者维持2。实体结束符后另有 `snapshot_trailer_bytes=2`，不计入blockBytes；再接内嵌命令及终止字段。详见 [projection.md](projection.md)。

profile原reader为 `f2590`，版本仍12：三个C string、打包flag、两个ZigZag有符号64位varint、1190项库存、142字节进度、打包布尔组及扩展。公开handle、support PIN、永久昵称与identity33凭据分别存储。hasPasskey是进度后布尔组的第四位，不新增字节。talents1、Gallery2、visited_maps6及差分XOR1终止规则未变；天赋14字节，Gallery85物种。新旧reader均只有tag1..16与default，没有新增tag17；default循环控制调整不改变本地生成的完整profile。

Passkey请求challenge99/create46/get72，返回challenge40/failed1。保留既有WebAuthn校验与SQLite持久化，使用原生对话框。永久昵称由nickname2提交，经profile69及实体name同步。客户端仅沿用两个网络URL适配点，不增加画面或更改Wasm。

## 验证范围

`reference/8dc46ade/evidence/commands/protocol-runtime-samples.json` 记录原分发器15条应用命令、连续15条和288事件链、额外边界及五个非handle u32实际写入；profile恰好消费1476字节并核对Exp、库存、进度、hasPasskey、天赋及Gallery。派生探针只追加函数导出，其他section保持原哈希；skip-effects的事件样本验证消费边界，不独立证明UI副作用。

世界原函数探针另在 `reference/8dc46ade/evidence/entity/`。独立codec有500例观察、476例合法输出/状态核对。原客户端浏览器与服务端回归结果见 [迁移报告](../../reports/client-update-8dc46ade.md)；历史录制、截图及报告继续保留原build。
