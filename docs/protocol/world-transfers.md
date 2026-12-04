# 冻结原客户端的地图切换投影

当前应用适用于 build `367f7f58cf1d58cdab9c5375804f83d84adb471f`，WASM SHA-256 `0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10`。本页下方 f1412／f2108 函数号、旧 ID 和 seq 轨迹均是旧 build 的历史证据，不可直接用于当前编解码。当前编号见下表。依据是已冻结的消费者、本地真实 socket 验收及下述官方录制；本地验收不等同于官方服务端规则证明。

| 用途 | 2026-11-30 录制 ID | 当前常量／ID |
| --- | ---: | --- |
| 地图资源字段 | 81 | `entity_field::map_resource`70 |
| 门 RGB 字段 | 73 | `portal_color`99 |
| 位置 x / y | 24 / 23 | `position_x`29 / `position_y`31 |
| 相机 x / y | 95 / 94 | `camera_x`62 / `camera_y`68 |
| 视图 flags / follow | 89 / 91 | `view_flags`63 / `view_follow`67 |
| 传送开始／结束命令 | 89 / 67 | `server_command::warp_start`96 / `warp_end`14 |
| 输入命令 | 65 | `client_command::input`2 |
| transform component | 4 | `entity_component::transform`7 |

原始 2026-11-30 文档完整保存在 [归档](../../reference/2026-12-04/evidence/client-update/baseline-docs/docs/protocol/world-transfers.md)。下面从旧版原件和官方录像恢复的状态机仍是实现依据；稀疏字段已按当前常量重新排序，原片段保留旧版本身份。

地图使用旧版 ECS component 22，安装函数 `f1066`；稀疏字段 81 交给 `f2092` 读取两个 varuint。第一个存为 region+12 的 u16 kind，第二个存为 region+16 的 u32 seed/cache key。读取完成同时把 region+20 的延迟资源引用归零，随后 `f1938 → f464(region+12)` 按新 kind 解析嵌入资源。因此普通静态地图可以由同一 socket 上的世界投影切换，无需自绘客户端或修改原件。

地图名称表在 Wasm memory 4391728，共 30 个 u32 C-string 指针，`f811` 按零起始索引分配 ID。完整表和逐字段证据见 [投影字典](projection-fields.json) 与 [原件指令证据](evidence/projection-static.json)。本批实际接入的 ID 如下。

| 地图             | kind |
| ---------------- | ---: |
| Training Grounds |    0 |
| Garden           |    1 |
| Desert           |    2 |
| Ocean            |    3 |
| Jungle           |    4 |
| Ant Hell         |    7 |
| Sewers           |   17 |
| Factory          |   19 |

地图资源名称与路由 ID 是两个不同身份。`map-0` 的标签同时列出 training_grounds、garden、crystal_room，不能当作单个实例 ID。名称表包含 pyramid（20），但没有对应嵌入 TMJ，故动态布局留为 unresolved，不以别图代替。

普通实体的地图归属由 transform parent 建立，`f812` 沿父实体解析 component22。切图必须先清理源世界实体及关联 owner、slot 和重播缓存，再安装目标 region、player 和 view；同一 projection 的删除段由 `f1412` 在实体记录之前消费。只清服务端缓存而不发删除会保留原客户端实体；无删除重发 region/view 也会在消费者列表中添加重复记录，已有 W1-unconfirmed 原浏览器证据表明这会令渲染器越界。

world tick 需要在同一 epoch 内保持递增。旧 tick 的实体正文受 `f1412` 的累计最大 tick 门控；可靠请求 ACK、物理回执与 projection baseline 是独立状态。新的目标 baseline 不应继承源 map 的待重播记录，旧 ACK 也不得确认尚未发布的新 baseline。服务端迁移 operation 与客户端 tick 的关联由应用层维护；operation 字符串不被当作新 wire opcode。

传送门与离场旋转另有本地官方录制依据：`data/local/recording/From-Training-Ground-To-Garden/`。seq331 的 Training Grounds 门包含 components 2/4/7/20/23，半径 100、图层 7、RGB `ffffff`；Garden 到达基线同样含白色门。冻结消费者 `f1412` 的稀疏字段 73 调用 `f1478` 安装 component20，并读取三个 RGB 字节，`f1430` 绘制多层旋转多边形。服务端将已启用静态路由的门接入此原生组件；未启用的目的地不显示入口。门句柄随源地图删除，重建时重新安装，普通增量和 Ready 循环保留现有门，避免重复组件。

传送花朵必须分为可见旋转与离场两个阶段。录制 seq18144（130415ms）先设置 flower flags32，保持 health177、renderer flags0、图层16和半径25；到 seq18300（131396ms）才变为 flags96、health0、renderer flags1、图层6，并清除 view follow，同帧花瓣 health0/renderer flags1；seq18303 随即将 flower flags 改为64。`f633` 对 `flags & 96` 启动旋转，但 `f2585` 会将 renderer flags1 的实体在150ms内淡出。因此从 flags64/renderer flags1 开始等待会跳过约981ms的可见旋转。

可见自转期间还必须继续发布 flower与petal的fields23/24，及跟随flower的camera94/95。录制多条物理socket会乱序到达，例如 seq18159 的tick41671313晚于tick41671316到达；按到达时间分析会误判轨迹。按tick排序后，花朵确实围绕门中心(10240,19968)运动；后段ticks41671337..43的轨道半径中位数47.888，平均角速度约−10.611 rad/s，此时客户端command65的移动距离已为0，不能归因于用户绕圈。花朵自身radius字段仍为25。同期花瓣位置也持续更新，不能仅保留flags32并冻结源世界所有位置。逐tick轨迹、去重后的输入与花瓣位置见[公转录制证据](evidence/portal-orbit-recording.json)。

seq18300 的实体终止符之后还嵌有命令89（`59`，无参数），其 tag41671345 为该帧 tick41671344 加1；随后四帧重复相同tag。冻结消费者 `f1412` 按此前最大tick去重，`f2108` 的命令89设置原生传送状态5104120；`f1951` 据此播放圆形收幕，`f2078` 同时抑制死亡界面。目标花朵基线 seq18459（132855ms）同帧命令67（`43`，无参数）清除此状态。两条命令必须随对应实体帧原子发送，避免 health0/follow0 与传送模式之间出现死亡界面。view字段89值2不作为黑屏指令使用；它与命令89属于不同字段空间。

实现先保留源投影可见旋转980ms，再进入离场并收幕1040ms，随后删除源实体并发布目标基线和当前 warp_end14（录制为命令67）。迁移操作在移除源body之前保留真实入门位置和对应源门中心；可见阶段通过现有position_delta逐帧更新身体、花瓣和相机。绕门轨迹从入口连续衔接，采用测得的−10.6 rad/s与约47.5轨道半径；径向过渡为局部近似（指数系数10/s），并非已还原官方力学。花瓣延续原有相位、半径及world的公转速度，保留激活阴阳的方向设置，直到淡出阶段才消失；这一阶段只有投影，没有第二个权威源body。没有真实源门的开发直接切图不合成绕门轨迹。

录制的目标region比目标花朵早419ms到达，这是跨连接录制的到达间隔；本地同一socket将目标region/player/view合并发布，不人为增加这段网络等待。源投影的health0只用于消失，目标生命值仍由服务端权威状态决定，传送不计作死亡。动画帧回执不能确认目标操作或放开目标输入，直到真实目标基线发布后才设置回执下限。重播保留同帧命令并用新tick重新标记；物理重连若需完整重建，或传送中退出到Ready，目标基线需附当前 warp_end14（录制为命令67），避免残留黑幕。

`W3-portals` 通过原件鼠标离开并重新进入门，检查实际画布白色门、旋转阶段的世界花朵黄色像素和连续角度、身体绕门及五片花瓣绕身体的连续轨迹、原生圆形收幕、无死亡/Continue界面、目标花朵重新可见、到达后输入、收幕中重连及传送中退出。轨迹每30ms独立只读采样，避免截图延迟令快速公转角度混叠。`W3-static-edges` 同时检查21条边切换后的门数量，排除源门残留。2026-12-03 的纠正证据与验收见 [传送验证记录](../verification/portal-transfer-correction.json)。

本地验收入口为 `tools/client/w3-cases.mjs`，只使用现有只读 Wasm观察器、原件键鼠输入与权威开发夹具。逐地图验证实际资源加载、单一 region/view、原战斗和掉落渲染、持久入库、原死亡/Continue/Ready、地图进出和物理重连。2026-12-02 的[验收记录](../verification/w3-acceptance.json)汇总35个不同用例的通过证据：全量34/35，静态边隔离生态战斗后复验1/1（21条边）；原失败报告保留。实际画面与逐case记录位于对应 `reports/local/w3-*/`。

当前版本回归状态见 [迁移报告](../../reports/client-update-2026-12-04.json)；上面的 2026-12-02／03 验收记录属于旧 build。
