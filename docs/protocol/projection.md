# 当前构建的实体投影

本文只适用于 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。实现位于 `server/wire/projection.hpp`；字段、目标地址和未知项见 [projection-fields.json](projection-fields.json)，可逐行复核的原件指令见 [evidence/projection-static.json](evidence/projection-static.json)。这些是固定原件的消费者证据和本地消息实验，不是官方服务器抓包。

## 世界帧

外层 codec 解开之后，S→C opcode 1 的顺序如下。整数 varuint、浮点和字符串规则沿用 [codec.md](codec.md)。

| 顺序 | 类型 | 消费者与含义 |
| --- | --- | --- |
| 1 | u8 = 1 | 世界消息 opcode |
| 2 | varuint | epoch；`f4027` 丢弃旧 epoch，较高 epoch 重置世界 |
| 3 | varuint | tick；`f1412` 写 `STATE+1356` |
| 4 | varuint | 客户端可靠请求累计 ACK；写 `STATE+1436` |
| 5 | varuint | blockBytes；从删除区起至实体 u32le 零结束符止的总字节数，不含命令流前的第三个 skip 字节 |
| 6 | 删除区 | varuint 删除数量、一个未知 skip 字节、每项 u32le handle |
| 7 | u8 | 第二个未知 skip 字节；当前本地 writer 发 0 |
| 8 | 实体记录序列 | 见下一节 |
| 9 | u32le = 0 | 实体序列结束 |
| 10 | u8 | 第三个未知 skip 字节；当前 writer 发 0 |
| 11 | varuint = 0 | 内嵌可靠命令流结束；非零 tag 会分派到 `f2108`，W1 只发送空流 |
| 12 | 两个 u8 | 未知 skip 字节；当前 writer 均发 0 |
| 13 | varuint | 末尾整数；原件消费但未确认业务含义，当前 writer 发 0 |

skip 字节的业务含义未确认，不能将它们命名为保留 flag。客户端回发的世界回执证明帧头被读取；它本身不能证明实体正文完整消费或最终画面成立。可靠请求 ACK 也不等于世界回执，区别见 [transport.md](transport.md)。

实体的 u32le 零不是世界帧结束。W1 的空命令尾部为 `00 00 00 00 00`，分别对应 skip 1 字节、可靠 tag 0、skip 2 字节和末尾 varuint 0。`f1412` 最后按消费游标对缓冲区的一段重新 XOR；若 writer 在实体零结束符处提前结束，游标可超出消息末尾并改写相邻排队帧。其表现包括后续 tick 被改大、最大 tick 滞留、合法 delta 被旧 tick 门控丢弃。修复必须补齐尾部，不能通过抬高 tick 绕过。

`f1412` 先把传入 tick 写入 `STATE+1356`，并把 `STATE+1352` 更新为旧值与传入值的最大值。删除和实体正文只在传入 tick 严格大于旧 `STATE+1352` 时解析；旧 tick 仍可能更新帧头与请求 ACK。检查 delta 时必须同时观察 latest tick 与累计最大 tick，不能只看回执。该分支不证明旧包已经应用到实体。

旧 tick 路径直接跳过 `blockBytes`，再跳过第三个 skip 字节后解析命令。空投影的 `blockBytes` 为 7：删除数量 0、删除 skip、实体 skip 和四字节实体结束符。若只计算删除区，重复包中的实体数据会被误作命令并造成原客户端内存分配失败。连接恢复保留未确认投影的原始 tick，随后发送新的空心跳；同一投影即使先从另一物理连接到达，也只应用一次。原件分支和录像逐字节边界见 [snapshot-replay.json](evidence/snapshot-replay.json)。

## 实体 header、组件与字段

每条实体记录先写 u32le 完整 handle，再写 u8 header。原件将 header XOR 24 后使用：

| 解开后的 bit | 已确认行为 |
| --- | --- |
| 1 | 进入按组件固定顺序读取字段的 full 分支 |
| 2 | 跳过组件安装流 |
| 32 | 设置实体内部 `+56` 的 bit 0；标记首次到达实体，本地用于触发掉落出现动画 |
| 64 | 组件安装流改为固定 u32le mask |

未设置 bit 64 时，组件 ID 使用正的累计差值，每个差值先 XOR 1 再写 varuint；raw tag 1 结束。组件 1 对应 mask bit 0，组件 4 对应 mask bit 3，组件 11 对应 mask bit 10，组件 25 对应 mask bit 24。固定 mask 的高两位被消费者清除；其他组合的完整语义仍未覆盖。

普通稀疏记录的 header 为 24。当前 helper 先写 raw tag 1 结束空组件流，再按同样的累计差值 XOR 1 编码字段 ID，raw tag 1 结束字段流。稀疏字段会调用其所属组件安装函数；省略字段保留原值。组件流的移除/替换行为不应仅凭“空流”推断，当前 W1 helper 只使用已实测路径。

`full_transform_entity` 的普通 header 为 25，首次到达实体为 `25 | 32 = 57`，二者都解开为 full 分支。当前组件流为 `[2,4]`，编码为 `03 03 01`。组件 2 的 full 正文先读取一个 u8 到 component+12，再读取 f32le 半径到 +16；W1 的 u8 发安装默认值 0，其业务含义未确认。随后组件 4 严格按 parent handle、**vertical、horizontal**、angle 读取正文。该顺序由 `f1412` 的 sequential full 分支确认，不能把稀疏字段排列直接用作 full schema。其他组件的 full schema 尚不提供 writer。

新掉落物的第一条 full record 使用 header 57。2026-12-01 的原浏览器本地回归中，`f1412` 将其实体 `+56` bit 0 置为 1；掉落区域相对稳定帧的像素差异在约 1 秒内从 2904 个采样像素收敛到 0。普通 full/spawn 记录继续使用 25，避免给已有实体重复触发到达表现。

新花瓣也只在首次投影时做位置处理：full transform 的 x/y 临时写为 owner 花朵中心，并把该中心同时缓存为上次投影位置；下一条广播发送真实轨道位置，由原件原生插值形成从花心飞出的过渡。若缓存真实轨道位置，下一 tick 会误判为“未移动”，过渡不会开始。

组件 4 的两个坐标与相机字段 94/95 使用同一顺序（先 vertical 后 horizontal），这是消费路径而不是命名约定：`f1938` 用 component+28 与 view+144（camera x）求屏幕 x、用 component+24 与 view+120（camera y）求屏幕 y。2026-11-30 的原浏览器对照实验给出了这一结论的实测边界：按 (x,y) 顺序发送时，全量为 `(20736,24320)`、相机同步为 `(20736,24320)` 的角色被画在世界点 `(24320,20736)`（Canvas translate 实测 `(3626.7,-2536.7)`），中心 280×260 采样区没有角色像素；改为 (y,x) 顺序后角色落在屏幕中心，`W1-world` 的 full/delta 采样分别为 987/1334 个角色像素且质心相对裁剪中心为 (0, 0.2)，删除步为 0。中间更新也一致：delta 把角色改为 `(20896,24400)` 后，被绘制点实测为 `(24400,20896)`。因此读取端（`tools/client/world-observation.mjs`）从 +28 取 x、从 +24 取 y，服务端 writer 与字节级原生测试同步修正。

半径必须通过这条初始 full 路径建立。`f1239` 将目标半径 +16、前值 +20 和插值 enabled +32 初始化为 0。full 分支保存旧 enabled 状态，读取目标半径后，在旧状态为 0 时将目标 +16 复制到前值 +20；因此首次绘制立即得到 25。该初始复制是条件行为，不表示对已有组件再次发送 full 时会跳过插值。准确指令见静态证据中 `f1412` 的函数内第 4794–4962 行。

稀疏 field 15 的顺序不同：先求当前插值值并保存到 +20，设置时间戳 +24 和 enabled +32，再替换目标 +16。对新组件直接发 25 会从安装默认值 0 开始 120 ms 插值。`f874` 把这个插值半径传入 `f633`；后者的缩放为 `radius/25`，线宽为 `3/(radius/25)`，内圆半径为 `25−线宽/2`。例如首次绘制发生在更新后 1 ms，输入半径为 `25/120`，线宽为 360，内圆半径便为 −155，原 Canvas 会抛出负半径异常。较慢的调试运行可能等插值结束才绘制，因而掩盖这次序竞争。W1 修复是在 full 中先初始化组件 2，再写 transform；`basic_appearance_delta` 省略初始 field 15，字段 tag 从 1 直接递增到 28。没有改写浏览器状态或渲染器。

## W1 使用的字段

| 字段 | 组件 / 安装函数 | wire 类型 | 目标与证据边界 |
| --- | --- | --- | --- |
| 1 | 1 / `f650` | varuint | component+12；bit 的业务含义未知 |
| 14 | 2 / `f1239` | u8 | component+12；业务含义未知，也是 full 组件 2 的首项，W1 使用默认 0 |
| 15 | 2 / `f1239` | f32le | component+16；会更新前值、时间戳及插值状态；W1 初始外观消息省略它 |
| 22 | 4 / `f980` | u32le handle | parent 引用，经 `f613` 链接 |
| 23、24 | 4 / `f980` | 各 f32le | component+24/+28；分别是 vertical/horizontal（与相机 94/95 同序），不是自然 (x,y) 顺序；同时更新插值状态 |
| 25 | 4 / `f980` | u16le | component+32 的 f64 radians；乘 `2π/65535` |
| 28、29 | 6 / `f1068` | 各 u8 | component+12/+13；health/shield，`f1247` 各除以 255；UI 还用 +12 非零判断活体，初始发 255/0 |
| 31、32 | 7 / `f1237` | 各 u8 | component+12/+13；样式字节，W1 发默认 0；`f874` 使用 +12 的 bit 0，完整语义待补证 |
| 37、38 | 11 / `f1235` | 各 NUL UTF-8 | component+12/+24 的 C++ string；W1 发名称/空串，最终 label 语义仍需原 UI 验证 |
| 81 | 22 / `f1066` | 两个 varuint | map ID 存为 component+12 的 u16，seed/cache key 存为 +16 的 u32；`f464` 延迟解析地图资源，W1 发 `(1,1)` |
| 89 | 25 / `f730` | u8 | component+44；`f701` 读取 bit 2 参与连接画面状态 |
| 90 | 25 / `f730` | f32le | component+48；zoom，默认 1 |
| 91 | 25 / `f730` | u32le handle | component+52 的跟随引用，经 `f613` 链接 |
| 94 | 25 / `f730` | f32le | component+120；相机目标 **y**，前值 +124、时间戳 +128、enabled +136 |
| 95 | 25 / `f730` | f32le | component+144；相机目标 **x**，前值 +148、时间戳 +152、enabled +160 |

组件 4 指针在 entity+72，组件 6 在 entity+80；组件 25 指针在 entity+104。`f908` 将 entity+80 无条件传给 `f1247`，后者再解引用组件所属实体；缺少组件 6 会令主渲染循环发生内存越界。原浏览器在缺组件时停在旧画面；安装后会持续绘制，但字段 28 为 0 时显示死亡状态，因此本地活体投影发 255。不能只发位置、半径和外观字节。组件 11 使用实体 handle 的 hash 表和 entity+58 bit 2 标记存在，不能把 entity+108 当作名称组件指针。字典同时登记了其余已定位的稀疏分支，类型未恢复的项明确为 unknown。

视图组件的存在会填充 `STATE+1104` 的数量与 `STATE+1112` 的指针数组。`f701` 还检查档案、身份及其他连接状态；视图存在或设置 field 89 都不能单独证明已经入场。字段 87 是 bit presence + 可选 NUL string，字段 88 是 tag 0/1/2 的 variant；W1 不猜测填充。地图资源使用另一个已定位的字段 81。

相机坐标另由 field 94/95 提供，wire 顺序是 **y、x**。`camera_delta(view_handle,x,y)` 使用 header 24、空组件流和稀疏字段流，按 `5f <y:f32le> 00 <x:f32le> 01` 写入字段 tag 与值。`f730` 安装时将两轴的目标、前值和 enabled 清零；更新字段时先保存当前插值值，写时间戳及 enabled，再替换目标。`f1938` 对两轴分别使用 `previous+(target−previous)×clamp((now−started)/120,0,1)`。

这一顺序由消费路径确认：`f1938` 先从 view+144 取 x，再从 +120 取 y；分别加 owner+25504/+25508 的偏移，经地图边界钳制和相机平滑后，写 renderer+4/+8。renderer 为 `*(ECS+1388)+25520`。地图资源存在且 asset+132 为 0 时，钳制会结合地图尺寸、视口及 zoom；该资源字节的业务含义尚未恢复。地图实体 handle 改变的分支还会将两轴目标复制到前值。原件逐行证据覆盖读取、插值、地图钳制和最终写入，避免仅凭字段顺序猜测 x/y。

field 91 的跟随 handle 在此绘制路径中不会自动提供相机目标坐标。省略 94/95 会保留初始目标 `(0,0)`，即使 player 已位于 Garden 出生点，仍可能停在地图边缘视野。W1 的初始、位置变化、代际复用和恢复后的世界投影需要同时维护视图相机目标；坐标到达及最终可见角色仍由原浏览器验收。

## 开始页与 spawn

识别后的本地 baseline 是开始页投影：region、相机目标与 `view_delta(32770, 0, 4)`，但没有 player 的 full transform 和 appearance。原件在 view field 89 带 4 且无本地 player 时进入 title status 0，绘制 `Guest`、`Ready` 和 Garden 背景；此时 field 91 的 follow 为 0，角色不会出现。开始页仍使用同一 Garden 地图与相机中心，因此背景与 Ready 页位置由真实地图资源决定。

点击 Ready 后原件发送 command 25、payload `01`。宿主接受该请求后，在下一条 publisher tick 提交四个记录的 spawn 投影：player full transform（parent 为 32771）、appearance、相机目标与 `view_delta(32770, 32769, 0)`。将 view flag 从 4 改成 0 与安装 player 必须处在同一权威 tick；先安装 player 或先清 flag 都会产生可观察到的不一致。spawn 不重发 region，因此客户端保留了开始页已有的地图组件；只有整份恢复才会重装 region。

W1-start 的原浏览器证据为 `reports/local/w1-all/W1-start-page.png` 与 `W1-start-spawn.png`：开始页无 player transform/follow，点击 Ready 后 title 淡出、角色出现在屏幕中心并播放移动教程。

## 地图与出生点

主世界绘制函数 `f1938` 的相机跟随段同时要求视图和地图组件存在，后续地图段从组件 22 列表取首项，再调用 `f464(component+12)` 解析资源。只有 player/view 会留下持续更新的 HUD，不能构成合法世界入场。这里的 ECS 根为 `STATE+8`：地图组件数量位于 `ECS+972`，指针数组位于 `ECS+980`，对应 `STATE+980/+988`，不要与视图的 STATE 相对偏移混用。

组件 22 由 `f1066` 安装，大小为 304 字节，通过完整 handle 的 hash 表保存，entity+59 的 mask 32 标记其存在；没有直接实体指针槽。字段 81 经 `f2092` 读取两个无符号 varuint，分别存为 u16 map ID 和 u32 seed/cache key，并清空延迟资源引用。`f464` 用 ID 在 `4757936+12*ID` 查缓存，第二个整数参与缓存身份和程序生成地图的种子处理。普通 Garden 资源路径由静态名称表组成 `maps/garden.tmj`，不能据此推断完整服务器种子规则。

`f811` 为地址 4391728 的 30 项名称指针表按零开始的索引分配地图 ID：0 为 `training_grounds`，1 为 `garden`，2 为 `desert`，3 为 `ocean`，4 为 `jungle`；完整映射及原始表字节分别见字段字典和静态证据。组件安装默认 ID 为 65535，`f464` 将其视为未指定资源，因此只安装空组件仍不够。字段 82 只消费一个字节的 bit 0 并写 +28，字段 83 是经 `f613` 处理的 handle 引用，落在 +32/+36/+40；它们的业务角色未确认，W1 均省略。

普通实体的地图归属也取决于 transform parent：`f812` 从 transform+12 的父实体检查组件 22 并查表返回地图组件。W1 为 handle 32771 建立原点 `(0,0)` 的 map transform，稀疏写入 field 81 `(1,1)`；player 的 parent 为 32771，view 的 follow 仍指向 player。地图不通过 view field 88 指定。

本地 Garden 出生点取冻结资源 `reference/2026-11-30/embedded/maps/garden.tmj` 中 `warps` 对象组的 object 120。该 `respawn_area` 矩形为 `(19456,23040,2560,2560)`，中心为 `(20736,24320)`；地图为 121×121 个 512 单位的 tile。W1 full 使用该中心（wire 顺序为 vertical 24320、horizontal 20736），delta 使用 `(20896,24400)`，复用后使用 `(20616,24360)`。这些坐标避免了旧 fixture 在地图原点及负坐标处的边界问题；它们来源于原资源几何，不代表已经实现服务器的出生、碰撞、检查点或地图切换规则。原浏览器已按上述顺序消费这三次投影并持续绘制角色，证据为 `reports/local/w1-all/W1-world-*.png` 与 stages JSON。

## handle、删除与代际

handle 的低 15 bit 为槽位，高位为代际。当前本地示例的 player 为 32769（槽 1、代 1），view 为 32770（槽 2、代 1），map 为 32771（槽 3、代 1）；槽 1 的下一代为 65537。实体表按 512 个槽一块分配，每个实体占 408 字节，完整 handle 位于 entity+28。

删除消费者忽略 `<32768` 的 handle；已记录 handle 与收到 handle 的 XOR 大于 32767 时，也不删除当前槽中的新代实体。writer 发送完整 handle，内部地址从不进入 wire。浏览器验收必须观察 full、delta、delete、复用后旧删除和 reconnect 后新 baseline，不能以 C++ 编解码自洽替代。

动态实体、传送门和花瓣 HUD 共用槽位池。删除快照提交后将动态槽位归还，下一次分配将完整 handle 增加 32768；保留的未确认快照仍按原 tick 顺序重放。地图切换沿用同一池，不能重置分配游标而与已复用的槽位冲突。原先只递增、不回收的分配器在反复切换 Antennae 后会耗尽槽位；原客户端实时回归可用 `node tools/client/world-features-test.mjs --antennae-switches` 复现并验证。

## 验证与剩余范围

静态身份：Wasm SHA-256 `5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633`；WAT SHA-256 `054a6009322a9144f62c7bbd35edc00676ad674c1e7c9e3b782ee3fc3efb61b9`，WABT 1.0.42；REA `ev_2575faec532ced60518d894d17f8e7546397abf236535f844e0860ec3f81e080`。

当前恢复范围是 W1 最小投影，包含 Garden 地图资源、开始页、Ready 到 player/spawn 的转换及玩家地图 parent。health、物种/rarity、owner/team、花瓣、检查点、地图切换和短时事件尚未由这里的 helper 实现。最终 start/Ready/full/delta/delete/reuse、原 UI 和重连结果以本次浏览器报告为准；存在 helper 或帧 ACK 不构成 W1 放行。
