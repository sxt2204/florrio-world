# 当前构建的连接与消息契约

本文只适用于 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。来源是固定原件的静态读取路径、原件函数重放，以及本地 C++ 服务发出消息后原浏览器的实际消费；没有把本地回复记作原服抓包。函数号不能跨 build 使用。

原件身份、参数和变换 fixture 见 [codec.md](codec.md)，发现路径与网络适配见 [discovery.md](discovery.md)，逐条消息登记见 [messages.json](messages.json)。较完整的反编译定位与待证假设保留在 [transport-recovery.md](transport-recovery.md)。

## 分层与连接生命周期

一个 WebSocket binary message 承载一帧。每条物理 socket 单独保存外层 codec 的 TX/RX 状态；不能在连接之间共享，也不能将两个消息拼接后只变换一次。首个访客识别帧为逻辑 opcode 48；本地宿主要求两个 build 字符串都精确匹配固定 build，并拒绝尾随字段。codec 的保留 opcode 及状态推进规则见 codec 文档。

服务端逻辑 opcode 5 的可靠命令体还有第二层静态 XOR：epoch 后的全部 sequence/command/fields 字节与原件线性内存 `4264064` 的 256 字节 key 循环 XOR。C→S 可靠请求 opcode 1 使用同一层。它独立于外层 codec，编码顺序是先构造逻辑消息，再执行外层变换。

S→C opcode 2 是压缩封装：u32 little-endian 解压长度，随后为 LZ4 风格的块；`f1609` 解压后递归处理。当前服务端直接发未压缩消息，没有实现压缩输出。不能把裸 opcode 2 当作 S→C ACK。

账号凭证与连接恢复凭证不同。可靠命令 8 将账号 token 写入 `cp6_player_id`；S→C opcode 3 将连接 token 存入客户端 group。`f3328` 在替换物理 socket 上发 opcode 49 加连接 token。静态恢复显示同一 group 最多五条物理连接，恢复实现必须将它们绑定到同一逻辑会话。仅创建新页面并恢复 localStorage，证明的是账号恢复，不能证明 opcode 49 的物理连接恢复。

本地 `Sessions` 已将这些 socket 绑定到共享身份、epoch、tick、请求 ACK 和可靠命令序号，各 socket 的 Codec 独立。op49 返回保留世界的更新快照，不重发身份、档案或 full create；一个活 socket 负责 20 Hz 世界流，关闭后由下一个接管。全断开后五分钟内可恢复，最多保留 1024 组；这两个值是本地策略。原生测试已覆盖多连接请求去重、接管、全部断开后的恢复及未知令牌拒绝。原浏览器 `W1-reconnect` 已通过正常关闭 1000 后的真实 op49、同连接令牌/账号身份、ACK 保留、tick 继续、无刷新及无重复启动副作用；独立报告生成于 `reports/local/w1-all/report.json`。

op49 的恢复内容按确认状态分两种，均为本地策略，官方服务器行为未知：

- 客户端确认过 tick（op2 回执推进 `confirmedTick` ≥ 1）时，只重播它没有读到的投影，且按提交顺序一帧一条。合并成一条会把所有删除排到所有记录之前，于是被删实体的稀疏更新会重新安装它的组件；改成重发整份世界则会给客户端已有的 handle 再加一个 region/view，原渲染器会内存越界。`PendingProjection` 保存提交时的记录与删除列表，回执确认到该 tick 时清空；最多 16 条、64 个记录，超出时 projection 以 `std::logic_error` 拒绝（HTTP 409），不无限增长。
- 客户端没有确认过任何 tick 时，无法判断它是否已持有初始 world，因此删除本世界可能拥有的全部 handle（32769、65537、32770、32771）后重装当前投影。原件删除路径会按低位槽位与 generation 拒绝不匹配的 handle，所以该重建对“客户端什么都没有”和“客户端已有完整世界”两种情况都安全。

这两条路径都有原浏览器覆盖：`W1-unconfirmed` 对 delta/delete/reuse 逐个“提交后丢弃并按 op49 恢复”，断言 `resyncCount` 增长、去除 65 周期输入后的 `acceptedRequests` 不变、恢复后原 UI 继续绘制；`W1-rebuild` 用 `&recovery=rebuild` 让宿主在提交后清掉确认与重播清单，强制走整份重建，断言 `fullResyncs` 增长、无 `error`/`rejection`、角色仍可见。`/world/test/state` 因此新增 `group`（同一逻辑客户端的物理 socket 共享）与 `fullResyncs`，报告可直接区分“重播”和“重建”。

## 开始页与 Ready

识别与档案接受后，本地 baseline 不是直接可玩的角色世界，而是原件开始页：同一世界帧包含 Garden region、相机和 view，但 `view` 的 field 89 带 4，且没有本地 player 实体。原浏览器在该状态下进入 title 的 status 0，绘制 `Guest`、`Ready` 与 Garden 背景；此时客户端没有玩家 transform、没有 view follow。`view` 的 flag 4 是消费者状态的一部分，宿主只生成该投影，不写入浏览器内存或 UI 变量。

点击 Ready 后，原件可靠请求队列发出 command 25，payload 为一个字节 1。宿主把它作为开始页进入世界的权威转换：下一条 publisher world tick 提交 player full、appearance、相机与 view（follow=player，flag 0）四个记录，客户端在同一逻辑会话内淡出 title、进入可操作世界。开始页与 spawn 都是普通 world projection，各自占用递增 tick；未确认时仍走 op49 的逐条重播或整份重建，且转换不重发身份/档案。客户端会按约 200 ms 重试未 ACK 的 25 和 65，收到覆盖其 sequence 的 world ACK 后停止。

## 可靠请求、世界 ACK 与物理回执

可靠请求体没有通用记录长度。当前明确读取边界的 C→S 请求是 1、2、25、26、51、65、68、87、93。command 1 来自渲染循环中的 `f1938`，payload 固定为 little-endian u32 + u8，共 5 字节；原浏览器静止约数十秒后实测为 `03 80 00 00 02`，本地保留字节并推进 ACK，不猜测字段业务含义。command 2 在 hotbar/reserve 操作后出现，payload 为 5 个 opaque 字节（实测 `00 01 00 05 00`），本地保留字节并推进 ACK，不猜测尚未实现的装备语义。command 93 来自 `f1985` 的聊天提交，字段依次为 C string 消息、varuint 数值字段和 C string 目标；默认本频道发送 `hello` 时实测 payload 为 `hello\0 00 00`。本地只解析边界并推进 ACK，聊天投递语义仍未实现。command 65 每记录恰好 14 字节（u8 + 两个 f32 + u8 + f32），是启动后持续出现的输入记录。G3 将其解释为按钮位、相对极坐标（angle/distance）、field3 与 zoom；服务端按相对方向与 distance 在 tick 边界移动，具体见 [玩家生命契约](../player-life.md)。`requests.hpp` 遇到未知 command 时保留已解出的前缀和完整 opaque tail，然后停止。不能扫描 tail 猜测下一条消息。

S→C 世界帧 opcode 1 在 epoch 后依次读取 tick、C→S 可靠请求累计 ACK 和删除区长度。`f1412` 将累计 ACK 写入 `STATE+1436`，移除 `sequence <= ACK` 的请求；`f1939` 约每 200 ms 重发未确认请求。服务端只能确认连续、完整解析并已处理的请求，不能跨过未知或未处理的序号。sequence 0 是瞬时记录，不能推动累计 ACK。

物理回执发生在应用层之前：

| 客户端接收 | 客户端回发 | 含义与限制 |
| --- | --- | --- |
| S→C opcode 1 | C→S opcode 2 + 两个 varuint | 当前读到 epoch/tick；服务端 baseline 保留策略仍需单独验证 |
| S→C opcode 5 | C→S opcode 4 + 两个 varuint，第二值非零时 | epoch 与仍未解除可靠 XOR 的首个 varuint，不是明文可靠序号 |

例如可靠明文从 sequence 1、command 8 开始时，XOR 后为 `c9 0b`，实际回执 `04 00 c9 0b` 的第二值为 1481。不能按“可靠序号 1481 已确认”丢弃消息。`parse_client_ack` 将其命名为 `opaque_header_value`。后续 ACK/重连测试必须区分这三类字段：客户端请求累计 ACK、世界接收回执、可靠密文头回执。

`parse_client_receipt` 已统一读取 opcode 2/4 的两个 varuint，检查 epoch 并拒绝尾随字节；二者均不推进请求 ACK，也不触发未支持应用请求通知。op2 的 tick 只有在不超过已排队 world tick 时才单调推进 `confirmedTick`，旧/未来/错 epoch 回执均不回退确认状态；丢失回执不会自动确认排队帧。官方回执驱动的服务器 baseline 保留/重试策略仍未知。

`f4027` 丢弃旧 epoch；较高 epoch 会重置世界。它记录已见的最大 S→C 可靠序号，但旧序号仍会调用 `f2108`，因此不能依靠客户端消除非幂等命令的重复副作用。

## 访客档案与本地状态

opcode 48 携带空凭证时创建随机 32 字节、编码为 64 个十六进制字符的 token；已知 token 恢复同一 SQLite 账号；未知的外来 token 创建新 token，不采用外来字符串作为身份。W1 档案是显式的本地空档，不代表官方新号赠送规则。

command 59 的 blob 由 `f1711` 读取，版本为 11，含账号 token、关联账号显示名、永久昵称、打包标志、两个 ZigZag 编码的 64 位有符号 varint、1190 个库存 varuint、142 字节进度和尾部设置。三个字符串中第二个是 Discord/Apple 关联账号的显示名，访客为空；第三个才是标题页读取的永久昵称。第二个有符号 varint 是累计 Exp。`f1711` 通过 `f1142` 解码后交给 `f1705`，由客户端更新原生等级条。库存额外一行及进度各 bit 的含义仍未知。扩展设置以 raw tag 1 结束。

### 永久用户名

原客户端在开始页判断当前访客已达到等级 10（等级由客户端按累计 Exp 自行计算）时，用标题页的名字对话框替换 Ready。对话框文本和数据段中的规则是：3~13 个 `[A-Za-z0-9_-]` 字符，至少 3 个字母或数字，不能出现连续 `_-`，且名称永久、唯一。点击 OK 时客户端通过 `f4319` 在可靠请求缓冲区写入 command 68 和一个 C string 昵称，随后把 Ready（command 25）一并排队；2026-12-02 的原浏览器输入 `Tester` 实测同批请求为 `54 65 73 74 65 72 00` + `06 19 01`。

宿主在 `requests.hpp` 只把 command 68 解析为一个 C string，并在 `Session::receive` 中交给 `Guests::set_name`。数据库迁移 7 为 `profiles` 增加 `name` 列和 `COLLATE NOCASE` 唯一索引；已设置的名称不会被后续请求替换，同值重试幂等，大小写不同的同名会被拒绝。通过后立即发 command 59，昵称放在第三个字符串。标题页因此显示昵称而不是 `Guest`，不再重复弹窗；世界中的玩家实体名由 `WorldInstance::enqueue_name` 在 tick 边界应用，所以本人 HUD 和其他客户端看到的是同一昵称。重连、重生和重新加入都从 SQLite 的 `profiles.name` 恢复。

拒绝路径（例如 `name-taken`）不写档案，发送 command 52 系统通知 `Nickname already taken.`（与原件 `UI/Title/Name/AlreadyTaken` 文案一致）；永久名变更使用原件 `This name is permanent and cannot be changed later.` 文案。原客户端在提交时会乐观地继续 Ready，因此本地宿主不会把玩家停在不可重试的空白页：本次仍以 `Local guest` 进入世界，通知留在左下角，下一次开始页会再次要求选择名称。官方服务器对拒绝的具体恢复命令尚无抓包，不能声称已还原；`UI/Title/Name/AlreadyTaken` 等字符串只作为静态资源证据保留。

验证：`world_session:nickname_session` 覆盖边界、幂等、永久与重名；`npm run test:name` 用原浏览器覆盖设置、HUD 显示、标题恢复和重名拒绝，报告写入 `reports/local/name/report.json`。

Mob Gallery 使用设置 tag 2（首次出现时 raw tag 3）。该 tag 后跟 varuint 长度和 `f1704` 数据块。数据块以 varuint 掩码长度 85 开始，每个物种占一个字节，按客户端物种 ID 排列。字节的低八位依次对应 Common 至 Super。掩码之后按物种 ID、稀有度顺序写入置位项的 varuint 累计击杀数。`f3454` 在账号档案可用且任一物种掩码非零时显示图鉴按钮。首次击杀、之后的击杀和恢复账号都通过绝对档案值同步。

错误回复使用 S→C opcode 0、reason 4（`kProtocolError`），随后关闭 socket。原件 reason 0/1 可进入版本刷新路径，本地协议错误不使用它们。command 52 使用原件的系统通知消费者：C string + RGB 三个 u8。未支持请求的可见反馈和日志必须由实际会话测试确认，不能只以编码函数存在为通过。

## 宿主边界与证据范围

`world_host` 使用 C++20、Boost.Beast 和 SQLite；监听 loopback。开发测试 `world_host_dev` 额外提供只读 GET `/world/test/state`，POST `/world/test/disconnect`（通过正常关闭码 1000 关闭游戏物理连接并保留共享会话，供原浏览器恢复测试使用），以及 POST `/world/test/notice`（向 publisher 发送一条真实的 S→C command 52，验证原件 system message UI，不改变世界、Ready 或档案）。生产二进制不提供这些路由。`/world/test/state` 暴露 `playing` 与 `inputRequests`，浏览器报告可区分“未进入开始页/世界”和 65 周期输入，而不用比较会自然增长的累计请求数。HTTP/WS 路由均为本项目定义。宿主只接受 binary frame，限制单帧 1 MiB、应用逻辑帧 64 KiB、发送队列 4 MiB/128 条；关闭握手超时 2 秒。Node 启动壳转发实际 socket，保留 HTTP upgrade 已预读的首帧字节。

开发 POST `/world/test/projection?step=delta|delete|reuse` 顺序生成真实世界增量：移动 handle 32769 到 (160,80)，删除该 handle 并清除 view follow，再在同一 slot 以 generation 2 的 handle 65537 创建 (-120,40) 实体并重新绑定 view。每步由唯一 publisher 发送，重复/乱序返回 409；生产版无此路由。这是验证原件 full/delta/delete/handle 复用的固定夹具，不是玩家移动或重生规则。

当前可重放证据：500 组原件 codec 样本，其中 476 个合法样本与 C++ 字节和双状态一致；24 个空帧/超范围样本记录原件结果、本地明确拒绝。浏览器入口覆盖启动、新访客开始页与 Ready 进入世界、宿主重启后的同身份恢复、发现 offline/empty、世界投影的三个步骤族、错 build 与三种物理恢复；报告写入 `reports/local/w1-all/`，每次运行以自身 case 列表、连接计数和失败记录为准。观察层复制原 socket 字节、读取内存与 Canvas 文本，不修改 Ready、实体、库存或渲染状态。

W1 放行条件已由 `npm run test:browser -- --case 'W1-*' --output reports/local/w1-all` 的完整 case 列表关闭：启动、新访客开始页/Ready/进入世界、同身份恢复、发现失败、正常关闭/重连、世界 full/delta/delete/handle 复用/旧 generation 删除/过期包、未确认投影的两种恢复、错 build 与 system message UI。报告为 `reports/local/w1-all/report.json`（本地生成物，不入库），其中记录冻结清单文件数、每个 case 的真实 socket 开启/关闭数量，以及“已恢复消息 / 只读出但语义待证 / 尚未接入 UI”三张清单，清单正文在 `messages.json` 的 `releaseStatus`，报告直接引用同一来源。

W2 放行由 `npm run test:browser -- --case 'W2-*'` 的 `W2-01`..`W2-08` 与 `W2-G2`/`W2-G3` 关闭，报告为 `reports/local/w2-final4/report.json`（本地生成物）。它覆盖单人四方向/攻防、双人同图、墙/角落/花瓣接触、正常战斗阵亡与原 Continue、三客户端掉落争抢/物理重连/宿主重启、丢包/延时/抖动/队列饱和、手动/实时时钟与正式宿主无开发路由；`releaseStatus.w2` 记录同一 case 列表。放行不等于协议完成：其余组件 full schema、跳过字节语义、其他地图与 W3+ 玩法仍为未知。

静态证据：REA `ev_2575faec532ced60518d894d17f8e7546397abf236535f844e0860ec3f81e080`；Wasm SHA-256 `5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633`；WAT SHA-256 `054a6009322a9144f62c7bbd35edc00676ad674c1e7c9e3b782ee3fc3efb61b9`，WABT 1.0.42。核心路径为 `f3328`（识别）、`f1939`（可靠发送）、`f1609`（物理接收）、`f4027`（应用分发）、`f2108`（命令）、`f1412`（世界）、`f1711`（档案）。
