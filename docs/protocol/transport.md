# 当前构建的连接与消息契约

本文适用于 2026-12-04 观测的 build `367f7f58cf1d58cdab9c5375804f83d84adb471f`。数值常量集中在 `server/wire/protocol.hpp`，逐条消息在 [messages.json](messages.json)，外层变换在 [codec.md](codec.md)，世界实体在 [projection.md](projection.md)。旧版本文档保存在 `reference/2026-12-04/evidence/client-update/baseline-docs/`。历史浏览器通过记录不能自动证明新构建通过。

## 物理连接与逻辑会话

一个 WebSocket binary message 承载一帧，每条物理 socket 独立持有 codec TX/RX 状态。编码会推进状态，所以服务端必须按实际发送顺序调用 `encode_server`；先编码 snapshot 再把后来编码的 profile 插到发送队首，会令客户端从第一条消息起错位。恢复共享逻辑会话也必须使用新 socket 的初始 codec 状态。

| 方向 | 外层 opcode | 字段及作用 |
| --- | ---: | --- |
| C→S | 48 | 两个 build C string 之间夹账号 token C string；新访客 token 为空 |
| C→S | 49 | 连接 token；恢复 group，和账号 token 不同 |
| S→C | 3 | 连接 token C string |
| S→C | 5 | epoch varuint，随后是静态 XOR 的可靠命令流 |
| C→S | 1 | epoch varuint，随后是同一静态 XOR 的可靠请求流 |
| S→C | 1 | epoch、tick、请求 ACK、投影 blockBytes 和世界正文 |
| S→C | 2 | u32le 解压长度及 LZ4 风格块；`f1615` 解压后再次分发 |
| S→C | 0 | varuint 断开原因；本地协议错误使用 reason4 |

本地 guest hello 要求两个 build 都精确匹配当前 build，并拒绝尾随字段。空账号 token 创建随机本地 token；已知 token 恢复同一 SQLite 账号；未知外来 token 不直接成为本地账号身份。连接 token 单独索引共享的 epoch、请求 ACK、世界状态和可靠命令序号。原件 group 最多可持有五条物理连接，每条的外层 codec 仍独立。

本地恢复策略保留未确认投影的原始 tick，并按提交顺序一帧一条重播。已确认世界不能无条件重发 full：重复安装 region/view 会破坏原件的组件集合。完全没有确认 tick 时，本地先发送可能持有的 handle 删除，再重装 baseline。确认与重播策略是本项目实现，不能据此声称已恢复官方服务器的重试策略。

## 内层可靠命令

可靠消息的 epoch 后，sequence、command 和字段组成的整个正文与原 Wasm 线性内存 `442688` 的 256 字节静态 key 循环 XOR，下标从正文 0 开始。完整 key 在 `server/wire/identity.hpp`。新 key 开头为 `30 fc 7d 6b c4 0d 1b af`，与旧构建不同。先完成这一层，再执行外层 codec。

每条记录是 `sequence:varuint + command:varuint + command-specific payload`，没有通用记录长度。未知 command 不能跳过后继续扫描。当前原件命令消费者为 `f1969`，应用分发为 `f4246`；世界帧内嵌命令也使用同一消费者。

| S→C 命令 | ID | 当前写入的 payload |
| --- | ---: | --- |
| identity | 92 | 账号 token C string，原件保存到 `cp6_player_id` |
| profile | 24 | varuint 长度及 version12 账户 blob |
| notice | 46 | C string 文本及三个 RGB u8 |
| pickup_notice | 79 | 原生拾取通知参数，见 `combat_projection.hpp` |
| settings | 22 | varuint 长度及累计差分 XOR-1 设置字段 |
| initialize | 70 | varuint 长度的原生设置初始化 blob；本地识别时发长度 0，采用客户端默认设置 |
| craft_result | 95 | 成功 bool、来源 descriptor、产出和消耗量 |
| warp_start / warp_end | 96 / 14 | 无 payload |
| lightning_arc | 75 | 四个 f32 坐标 |
| hit_flash | 58 | u32le handle 及归一化强度 u8 |
| combat_number | 99 | u32le handle、kind u8、绝对数量 f32 |

原件仍会解析重复可靠序号的 payload，只抑制部分运行时副作用；服务端不能假设所有非幂等命令都会被客户端去重。当前 code 所用命令边界已与新原件各分支复核，函数体大小变化本身不表示 wire 增加字段。

## C→S 请求与回执

当前主要请求 ID：Ready45、input2、initialize17、nickname6、renderer_state9、renderer_scale37、chat74、world_loaded72；装备与天赋等完整列表在 `protocol::client_command`。这些可靠命令 ID 与外层 opcode、entity field、profile extension tag 分属不同编号空间。

input2 的原件字段是按钮 varuint、方向 f32、距离 f32、控制字节和 zoom f32。方向与距离仍为相对极坐标；移动消费者新 `f1976` 与旧版的计算一致。当前正常按钮位使用一个字节；不能把常见的一字节取值当作任意 varuint 的完整边界证明。未知请求时，本地保留已解出的前缀与 opaque tail 后停止，不能猜测下一条记录位置。

世界帧携带的是客户端可靠请求的累计 ACK。服务端只确认已连续、完整解析并处理的请求；瞬时 sequence0 不推进 ACK。客户端在 `f1972` 中重试未确认请求。物理回执另为：

| 收到的 S→C 帧 | C→S 回执 | 含义 |
| --- | --- | --- |
| world1 | opcode2、epoch varuint、tick varuint | 物理层已读到世界帧头 |
| reliable5 | opcode4、epoch varuint、opaque varuint | 仍未解除静态 XOR 的可靠正文首个 varuint |

第二种回执不是明文可靠序号。例如新 key 下，明文 sequence1 的首字节1 XOR `0x30` 得 `0x31`，回执中的 opaque 值是49。宿主将其命名为 `opaque_header_value`，不能据此删除“序号49以前”的命令。世界回执同样不单独证明实体正文与画面正确。

## version12 档案与 Passkey 边界

profile24 的长度边界由 `f1969` 消费，账户 blob 由 `f1720` 读取。其版本必须为12；依次包含账号 token、关联账号显示名、永久昵称、打包标志、两个 ZigZag 有符号64位 varint、1190个库存 varuint、142字节进度、打包布尔组和扩展字段。第二个有符号 varint 是累计 Exp。访客的关联账号显示名为空，永久昵称放在第三个字符串。

进度后的布尔组从三位增为四位，新增第四位为 hasPasskey。四个 false 仍只占同一个零字节；随后读对齐的有符号 varint，不能额外插入一字节。扩展 tags 保留：talents1、Mob Gallery2、visited_maps6，累计差分 XOR1，raw1结束。Gallery blob 由 `f1712` 读取，85个物种的八稀有度掩码之后按置位项写绝对击杀数。

本次迁移暂不实现 Passkey；账户 hasPasskey 保持 false。原件在支持 PublicKeyCredential、显示等级>=50且未设置 Passkey 时会显示原生提示。其 Skip 按钮由客户端执行10000ms倒计时后可用；本地保留该流程，不伪造已绑定凭证。Passkey challenge 请求3、响应11等边界不等于已实现凭证校验与持久化。

永久用户名继续由原生对话框提交 nickname6，本地持久化并通过 profile24 与实体名称同步。格式、唯一性与永久性是已有本地实现，不以这次 opcode 迁移重新定义规则。

## 验证与来源

当前原件 codec 的500个样本（其中476个合法样本输出与状态精确一致）、19项原生测试、21项 JavaScript 测试及42个浏览器场景已通过。最终场景与原始运行报告索引见 [browser-acceptance.json](../../reference/2026-12-04/evidence/client-update/browser-acceptance.json)，其中全量通过39项，三个夹具修正场景分别复测通过；原始失败记录保留。旧版 `w1-all`、`w2-final4` 等记录只保留历史意义。观察层读取原 socket、内存和 Canvas，不修改原件世界或 UI 状态。

原 Wasm SHA-256 `0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10`；WAT SHA-256 `df14f91b1937086128667bbadd429515517a94d669e0c34226c1a8708b130b8a`；REA `ev_9202cbadd9bab99ac8509cdd79842c5b403e615a2a47906b5efcecc3abd613c3`。静态命令匹配、字段载荷与 Passkey 分析见快照 `evidence/client-update/agent-auth-report.md`；模糊候选与旧版通过记录不能替代当前消费者与运行时验证。
