# 当前构建的连接与消息契约

本文适用于 2026-12-07 观测的 build `c9b02d71bd011d0b9e33907249e177901f06351b`。唯一版本参数源为 `protocol/builds/c9b02d71.json`，C++绑定生成为 `server/wire/protocol.hpp`；升级边界见 [协议版本层](../../protocol/README.md)。外层变换见 [codec.md](codec.md)，实体见 [projection.md](projection.md)，逐条应用消息见 [messages.json](messages.json)。迁移前本文原字节保存在 `reference/c9b02d71/evidence/content-update/baseline-docs/docs/protocol/transport.md`。

## 物理连接与逻辑会话

一个WebSocket binary message承载一帧，每条物理socket独立持有codec TX/RX状态。服务端按实际发送顺序调用encode_server，不能先编码snapshot再将后来编码的profile插到队首。恢复逻辑会话同样使用新socket的初始codec状态。

| 方向 | 外层opcode | 字段及作用 |
| --- | ---: | --- |
| C→S | 48 | build C string、账号token C string、build C string；新访客账号token为空 |
| C→S | 49 | 连接token；恢复group，与账号token不同 |
| S→C | 3 | 连接token C string |
| S→C | 5 | epoch varuint，随后是静态XOR的可靠命令流 |
| C→S | 1 | epoch varuint，随后是同一静态XOR的可靠请求流 |
| S→C | 1 | epoch、tick、请求ACK、投影blockBytes与世界正文 |
| S→C | 0 | varuint断开原因；本地协议错误使用reason4 |

本版这些外层opcode与上一版相同，codec参数和内层命令编号另有变化。原物理接收/分发为 `f1609`、`f3986`；应用命令分发为 `f2361`。

本地guest hello要求两个build均精确匹配当前完整build，并拒绝尾随字段。空账号token创建随机本地凭据；已知token恢复同一SQLite账号；未知外来token不直接成为本地身份。连接token另行索引共享epoch、请求ACK、世界状态及可靠序号。原group最多五条物理连接，每条仍有自己的外层codec。

本地恢复保留未确认投影的原tick，按提交顺序逐帧重播；确认世界不能无条件重新full安装。完全没有确认tick时，先删可能持有的handle再安装baseline。转场回执回收已读投影额度，目标baseline另有授权下限。这些是本项目的恢复实现，不能据此认定官方服务端采用相同重试策略。

world_snapshot的blockBytes覆盖删除数量、一个reserved字节、删除handle列表、**两个实体前reserved字节**、实体记录与u32le零终止符。本版 `snapshot_entity_prefix_bytes=2` 指删除handle列表之后的两个字节，相对 `4b854d78` 的一个字节增加一字节；无删除、无实体时blockBytes=8。实体零终止符之后另有两个skip字节，不计入blockBytes，才接内嵌命令。`snapshot_trailer_bytes=2` 相对 `4b854d78` 保持不变；这两个参数位于实体块的不同边界。精确顺序见 [实体投影](projection.md)。

## 内层可靠命令

epoch之外的sequence、command及字段组成整个正文，与原Wasm线性内存 **4417200** 起的256字节静态key循环XOR，下标从正文0开始。完整key在本版规格，SHA-256为 `ab9c792f5365b4c555808a17116c89b627bfc67ebbb1a6c1c263045848fff111`，开头为 `92 7e 56 b2 15 9c 80 09`。原发送/重试消费者为 `f1921`。先做这一层，再做外层codec。

本版应用层固定宽度u32（规格类型 `I`）先执行独立值变换：`wire = ROTL32(value,17)`，再以little-endian写入；原件为 `value = ROTR32(read_u32le(),17)`。它覆盖实体handle、删除handle、组件引用和hit/combat命令的首字段，也覆盖renderer_state的u32遥测及原件未命名u32状态。零值保持零，逻辑handle的slot/generation含义不变。此规则不覆盖组件安装mask、物理帧及可靠层的边界值、压缩长度、varuint、f32或f64；不能将任意四字节数据都旋转。原件范围依据为 `reference/c9b02d71/evidence/protocol/fixed-integer-audit.json`，参数为 `fixedInteger.u32DecodeRotateRight=17`。

该审计同时保留原命令87的五个非handle u32执行样本（0、1、0x12345678、0x80000000、0xffffffff），原 `f2361` 解码后的实际状态和消费边界均匹配。hit_flash/combat_number的执行探针仍使用skip-effects，只断言消费边界；其handle解码语义来自原指令，不据此宣称闪光或数字画面验收。

记录为 `sequence:varuint + command:varuint + command-specific payload`，没有通用记录长度。未知command不能猜长度并继续扫描。以下为本地应用采用的15条服务端路由：

| S→C命令 | ID | payload与作用 |
| --- | ---: | --- |
| identity | 99 | 账号凭据 token C string；原件保存到cp6_player_id |
| profile | 34 | varuint长度与version12账户blob |
| notice | 13 | C string文本与三个RGB u8 |
| pickup_notice | 88 | descriptor与数量varuint |
| settings | 51 | varuint长度与累计差分XOR1设置blob |
| initialize | 68 | varuint长度的原生初始化blob；本地发空blob以采用默认设置 |
| craft_result | 6 | 成功u8、来源descriptor、产出量varuint、消耗量varuint |
| warp_start | 0 | 无payload；本地采用default transition分支的兼容alias，见下文 |
| warp_end | 24 | 无payload |
| lightning_arc | 85 | 四个f32坐标 |
| hit_flash | 91 | ROTL17编码的u32le handle与归一化强度u8 |
| combat_number | 53 | ROTL17编码的u32le handle、kind u8、绝对数量f32 |
| passkey_challenge | 20 | varuint长度与challenge bytes |
| passkey_unknown | 15 | varuint长度与credential ID；本地不发送 |
| passkey_failed | 43 | 无payload，重置原生登录状态 |

`warp_start=0` 只表示**经原分发器执行验证的兼容alias**。原件没有唯一opcode guard：0、1、2及>=101均会到同一default transition分支。本项目选择0并不证明官方唯一warp-start编号为0；其余default aliases也不能泛化为所有未知命令都可安全跳过。完整清单与限定见 `protocol/inventory/c9b02d71.json` 和 `reference/c9b02d71/evidence/protocol/protocol-summary.json`。

重复可靠sequence仍可能解析payload，只抑制部分副作用。服务端不能假设所有非幂等命令都会被原件去重。

## C→S请求与回执

本版主要请求为Ready36、input83、initialize67、nickname25、renderer_state29、renderer_scale38、chat94、world_loaded76。装备、天赋等28项请求的完整编号与载荷均在规格的clientCommands/clientPayloads；它们与外层opcode、entity field、profile extension tag分属不同编号空间。

input83仍为按钮varuint、方向f32、距离f32、控制u8、zoom f32，相对极坐标规则保持不变；原输入写入函数为 `f2405`。常见按钮取值只有一字节，不能据此把varuint完整边界缩成u8。renderer_state29的u32遥测按上述ROTL17规则发送，本地只消费其字段边界，不解释该遥测值。未知请求保留已解析前缀和opaque tail后停止。

世界帧携带客户端可靠请求的累计ACK；本地仅确认连续、完整解析并处理的请求，瞬时sequence0不推进ACK。物理回执另为：

| 收到的S→C帧 | C→S回执 | 含义 |
| --- | --- | --- |
| world1 | opcode2、epoch varuint、tick varuint | 物理层已读世界帧头 |
| reliable5 | opcode4、epoch varuint、opaque varuint | 尚未解除静态XOR的正文首个varuint |

可靠回执中的opaque_header_value不是明文可靠sequence。新key改变首字节及可能的varuint延续位，不能沿用前版的数值例子，也不能据此删除对应明文序号以前的命令。世界回执同样不证明实体或画面正确。

## version12档案与Passkey

profile34的外层是blob，原账户reader为 `f2589`，Gallery reader为 `f2587`，经验reader为 `f2588`。内部版本仍为12：三条C string、打包flag、两个ZigZag有符号64位varint、1190项库存、142字节进度、打包布尔组及扩展。第一条为公开账户handle，第二条为本地未实现的support PIN（保持空），第三条为永久昵称。访问凭据由identity99独立传递，不能写进公开handle。

第二个有符号varint为累计Exp。进度后的布尔组第四位为hasPasskey，四个false仍只占同一零字节，随后按原bit reader边界继续有符号varint，不能额外塞入一字节。扩展tag保留talents1、Gallery2、visited_maps6，累计差分XOR1、raw1结束；天赋位图14字节。Gallery仍为85物种的八稀有度掩码及置位项绝对击杀数。

Passkey挑战请求70、注册17、登录82，服务端challenge20、failed43；这些载荷保留已有WebAuthn校验与SQLite持久化语义。原生对话框继续负责展示和输入，本次迁移不增加原client画面。永久昵称由nickname25提交并经profile34与实体name92同步。

## 本次证据与验证范围

[原件执行样本](../../reference/c9b02d71/evidence/protocol/protocol-runtime-samples.json) 验证15条应用路由、连续15条命令链和连续288条原生事件链的消费游标。探针仅向派生模块追加函数导出，其他section哈希保持不变；使用原 `f2361` skip-effects分支，不执行UI副作用。原profile reader恰好消费1476字节，另断言Exp、选定库存项、进度、hasPasskey、天赋和Gallery存储值；未列出的字段只验证消费边界。

独立世界reader执行样本在 `reference/c9b02d71/evidence/protocol/world-runtime-samples.json`，验证旋转handle/full parent、非零删除、删除列表后两个reserved字节及选定sparse存储值。其host imports大多为inert，不运行main或真实UI；字段范围见 [projection.md](projection.md)。

codec另有500个原件观察样本，476个合法样本核对输出及状态。所有这些限定探针均不替代完整原客户端验收；本次实际测试与浏览器结果见 [迁移报告](../../reports/client-update-2026-12-07.md)。旧版录制、截图和通过报告继续保留原build身份。
