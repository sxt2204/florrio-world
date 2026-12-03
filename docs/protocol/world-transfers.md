# 冻结原客户端的地图切换投影

本页适用于 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`，Wasm SHA-256 `5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633`。依据是已冻结的消费者、本地真实 socket 验收及下述官方录制；本地验收不等同于官方服务端规则证明。

地图使用 ECS component 22，安装函数 `f1066`；稀疏字段 81 交给 `f2092` 读取两个 varuint。第一个存为 region+12 的 u16 kind，第二个存为 region+16 的 u32 seed/cache key。读取完成同时把 region+20 的延迟资源引用归零，随后 `f1938 → f464(region+12)` 按新 kind 解析嵌入资源。因此普通静态地图可以由同一 socket 上的世界投影切换，无需自绘客户端或修改原件。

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

录制 seq18300 首次出现离场 flower flags96，seq18303 随即为64，约1040ms后收到目标地图基线。`f633` 对 `flags & 96` 启动旋转，component7 的 flags1 与图层6触发原生消失。实现发布 flags64/renderer flags1/layer6 后，保留源投影1040ms再清理并发布目标基线；生命值仍由服务端权威状态决定，传送不计作死亡。动画帧回执不能确认目标操作或放开目标输入，直到真实目标基线发布后才设置回执下限。录制中的 view字段89值2不作为黑屏指令使用。物理重连若需完整重建，可直接恢复目标世界并取消旧离场阶段。

本次原件验收新增 `W3-portals`：检查门组件、实际画布白色像素、门旋转相位、花朵旋转角变化、目标门数量与重连；`W3-static-edges` 同时检查21条边切换后的门数量，排除源门残留。

本地验收入口为 `tools/client/w3-cases.mjs`，只使用现有只读 Wasm观察器、原件键鼠输入与权威开发夹具。逐地图验证实际资源加载、单一 region/view、原战斗和掉落渲染、持久入库、原死亡/Continue/Ready、地图进出和物理重连。2026-12-02 的[验收记录](../verification/w3-acceptance.json)汇总35个不同用例的通过证据：全量34/35，静态边隔离生态战斗后复验1/1（21条边）；原失败报告保留。实际画面与逐case记录位于对应 `reports/local/w3-*/`。
