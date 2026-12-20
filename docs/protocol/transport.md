# 当前构建的连接与消息契约

本文适用于 2026-12-07 17:54:39（Asia/Shanghai）抓取的 `52618caec8c835bda88ce34c17aa6214ef3f7f84`，官方发布日期未知；抓取时站点首页返回 Cloudflare 403 challenge，未证明该 build 仍在线。唯一版本事实来源是 `protocol/builds/52618cae.json`；C++绑定为生成的 `server/wire/protocol.hpp`，JS/Python读取同一规格。上一版文档原字节保存在 `reference/52618cae/evidence/client-update/baseline-docs/`。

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

本版外层opcode与 `8dc46ade` 相同。世界消费者为 `f1568`，应用命令分发为 `f2418`，实体组件安装器为 `f2372`。guest hello要求两个完整build均匹配，拒绝尾随字段。账号token与连接token分开，未知外来账号token不直接成为本地身份；恢复逻辑会话保留共享epoch、请求ACK及可靠序号，每条物理连接仍独立编码。

断开opcode0仍读取原因varuint，并置connection+1801关闭标志；本版新增connection+1804原因状态与+1812存在标志，供原生Disconnected界面使用。与上一版相应分支的差异见[断开审计](../../reference/52618cae/evidence/protocol/disconnect-audit.json)。不能因为外层opcode未变就认定错误画面逻辑未变。

**恢复opcode的两种写入并存**：结构上与上一版恢复发送器逐行对应的 `f1475` 写入 100，但客户端的100项置换表与保留集无法表达100，任何走codec的帧首字节都必须是0..99或保留值；`f2242` 内联的同一握手写入 49。本实现取 49（`resume_hello=49`），并以浏览器重连用例作为判定证据；100 的观察记录在 `reference/52618cae/evidence/commands/REPORT.md`。

可靠回执的opaque值不是明文可靠sequence，不能直接用它删除可靠命令。世界回执只证明读到帧头，不证明实体或画面已应用。本地恢复保留原tick与发送顺序，重建baseline前删除可能残留的完整handle；这是本项目恢复实现，不据此推断官方重试策略。

## 内层可靠命令

正文由 `sequence:varuint + command:varuint + payload` 组成，没有通用记录长度。epoch之后的整个正文使用原 Wasm 线性内存 **443584** 起的256字节key循环XOR，从正文下标0开始，再做外层codec。key SHA-256为 `25bceedb9fb79ca0fe68c1a3fdd8a8dedbf5da39d3145a1237cb3dfa0aad4f10`，开头 `69 83 ba cf 0d cd 1b ef`；完整值在规格中。发送、接收、世界恢复XOR均直接引用同一key。

应用层固定u32（规格类型 `I`）继续采用 `wire=ROTL32(value,17)` 后little-endian写入，原件 `ROTR32(read_u32le(),17)`。覆盖实体/删除handle、引用、hit/combat首字段、renderer_state遥测及未命名u32状态。零值保持零；原始component mask、压缩长度、物理边界、varuint及浮点数不旋转。

| S→C命令 | 新ID | 上一版ID | payload |
| --- | ---: | ---: | --- |
| identity | 91 | 33 | 账号token C string |
| profile | 72 | 69 | varuint长度+version12账户blob |
| notice | 78 | 60 | C string文本+RGB三个u8 |
| pickup_notice | 70 | 27 | descriptor+数量varuint |
| settings | 43 | 68 | varuint长度+设置blob |
| initialize | 90 | 30 | varuint长度+原生初始化blob，本地发空blob |
| craft_result | 45 | 66 | 成功u8、来源descriptor、产出量varuint、消耗量varuint |
| warp_start | 10 | 78 | 空 |
| warp_end | 6 | 20 | 空 |
| lightning_arc | 62 | 75 | 四个f32坐标 |
| hit_flash | 97 | 83 | typed I handle+强度u8 |
| combat_number | 5 | 47 | typed I handle+kind u8+数量f32 |
| passkey_challenge | 96 | 40 | blob |
| passkey_unknown | 3 | 32 | credential ID blob，本地不发送 |
| passkey_failed | 82 | 1 | 空 |

**warp_start 在本版是明确的10分支。** 上一版被当作“id 0别名”的路径已不存在：新分发器的 default 分支形状整体改变，旧的0号业务含义无对应分支，不能继续按空载荷发送或忽略。未知命令保留opaque tail后停止；不能猜长度继续扫描。重复sequence也可能消费payload，只抑制部分副作用。

## C→S请求

本地操作结果与后续 profile 统一由 group 的发布 socket 按可靠 sequence 顺序发送；其他池成员只接收请求并排队回包。当前原件 `f5145:1388..1405` 把 `sequence <= owner+1440` 的命令传给 `f2418` 时置 skip-effects=1，因此跨 socket 的新结果先到会抑制旧结果。只重发请求或发送更新的 profile 无法修复这种遗漏。

服务端保留未确认可靠命令及原 sequence，在发布连接接管或恢复时先重放，再发送新 tick。只有同一物理 socket 上、发送于结果之后的正数世界 tick 回执才能释放这些结果；其他 socket、tick0、未来 tick、错误 epoch 及 opaque 可靠回执均不能释放。正常 TCP 流内无需额外轮询重发。保留队列按1024条命令或256KiB设准入上限，最多再容纳一批有界请求的反馈；超限的新持久化请求在扣材料前关闭该 socket，原有结果仍可恢复。含未知命令的批次也会先保留已提交前缀的结果，不会只返回未知操作提示。

回归用例为 `world_reliable_feedback`；`tools/client/plinko-protocol-probe.mjs` 执行原生 skip-effects 分支确认重复结果不再次结算待播放球；`npm run test:economy` 在原客户端制作提交后丢弃延迟的TCP结果流，验证恢复后结束等待并能继续制作。

28项编号与完整payload见规格的 `clientCommands/clientPayloads`。主要为Ready93、input73、initialize27、initialize_reply90、nickname2、renderer_state68、renderer_scale87、chat16、world_loaded53。装备、制作、天赋、设置和Passkey均已重映射；不能与外层opcode、实体field或profile tag混用。

原输入writer为 `f2215` 的对应函数：按钮varuint、方向f32、距离f32、控制u8、zoom f32，payload边界和相对极坐标语义未变。renderer_state的typed I仍旋转17位，本地只消费遥测边界。服务端只ACK连续且完整解析处理的请求，瞬时sequence0不推进累计ACK。

## 世界帧与profile

世界块完整顺序为 `deletionCount + reserved1 + deletedHandles + reserved1 + entityRecords + zeroHandle`。两个独立prefix分别由 `snapshot_deletion_prefix_bytes=1` 和 `snapshot_entity_prefix_bytes=1` 控制，均计入blockBytes；空块长度 **7**。本版把上一版的两个2字节reserved前缀都退回1字节，`snapshot_trailer_bytes` 仍为2且不计入blockBytes；再接内嵌命令及终止字段。详见 [projection.md](projection.md)。

profile原reader的对应函数版本仍12：三个C string、打包flag、两个ZigZag有符号64位varint、1190项库存、142字节进度、打包布尔组及扩展。公开handle、support PIN、永久昵称与identity凭据分别存储。hasPasskey是进度后布尔组的第四位，不新增字节。talents1、Gallery2、visited_maps6及差分XOR1终止规则未变；天赋14字节，Gallery85物种。default循环控制调整不改变本地生成的完整profile。

Passkey请求challenge46/create1/get57，返回challenge96/unknown3/failed82。保留既有WebAuthn校验与SQLite持久化，使用原生对话框。永久昵称由nickname2提交，经profile72及实体name同步。客户端仅沿用两个网络URL适配点，不增加画面或更改Wasm。

## 验证范围

`reference/52618cae/evidence/commands/` 记录本版分发器37条显式分支、60个不可达id及default分支的行号与归一化哈希，并与上一版逐分支配对；运输与 profile 事实在 `reference/52618cae/evidence/protocol/transport-profile-facts.json`。原函数 codec 探针有500例观察、476例合法输出/状态核对。世界与实体探针见 `reference/52618cae/evidence/entity/`。原客户端浏览器与服务端回归结果见 [迁移报告](../../reports/client-update-52618cae.md)；历史录制、截图及报告继续保留原build。
