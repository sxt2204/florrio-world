# Glass 吸附与返回轨道校准

使用 `data/local/recording/Glass` 的原始 WebSocket 端点，并核对同场 canvas 录像。原版行为是 Glass 可飞向怪物中心并穿过怪物；命中后的一秒内，它不再吸附同一个怪物，而是受普通轨道弹簧拉回。此前服务端只有伤害冷却，吸附仍持续指向怪物中心，造成 Glass 停在怪物内部。

## 来源和解码边界

录像 build 为 `6aaea4bfa7a614e676b08375af63f3e97ea9955c`，与 Jungle-2 的 `ecbdece7…` 不同。使用对应原始 `client.wasm` 重新识别，字段快照保存在 [glass-6aaea4bf-recording-spec.json](../protocol/evidence/glass-6aaea4bf-recording-spec.json)。位置字段为 x=14、y=11，flower flags=15、equipment=21、游戏时钟=49、petal owner=63。原版 Glass 是 petal type 79，Lentil 是 113；本次跟踪 flower `3483119` 的 Common Glass，目标为 Legendary Target Dummy `34303`（半径 79.5）。

原始 `events.ndjson` 的 SHA-256 为 `0f357853dbd34b36d0ce4bf9c3ebe8b1ec9ff6c0a78c8d928896b52e1c23894a`。只合并 epoch 1 中五条主连接 `page:62643.57`–`.61` 的同一代实体。每条连接独立维护动态字段，只共享已核对的完整记录身份，并拒绝同 tick 的位置或游戏时钟冲突；本次两者均为零。fixture 的每个端点保留 sequence、connection、字节边界、原生 tick 和游戏内时钟。

识别器没有恢复五个握手/设置命令（client initialize_reply、renderer_state、settings，server identity、initialize），因此不能声称 strict 识别或整场重放完成。所用实体字段及布局可识别；边界检查导出了 43,359 条实体记录、2,435 个 world frame。8 个帧错误和未知实体字段/组件停止点原样保存在 [glass-motion.json](../protocol/evidence/glass-motion.json)，没有把未解码部分算作行为证据。

## 两种配装

| 配装 | 原生 tick / Glass handle | 对应片段 | 离线逐点模型最大位置误差 |
| --- | --- | --- | --- |
| 3 个 Mythic Lentil，防御轨道 40 | 383870–383902 / 3572065 | `1cf9d617…webm` 约 10.70–12.04 秒 | 0.0067 |
| 无 Lentil，攻击轨道 280 | 385190–385221 / 3343349 | `ae667845…webm` 约 1.29–2.53 秒 | 0.0080 |

带 Lentil 的画面可见第 7–9 槽装备三个 Mythic Lentil，额外 attraction 合计 144。随后 equipment 在 tick 384539、384555、384566 分别清空这三槽；无 Lentil 样本位于全部清空之后，画面中的备用栏 Lentil 不参与加成。

从三个连续端点反解速度与加速度，比较朝怪物中心和朝旋转轨道目标的弹簧力。旋转 phase 使用完整样本区间之外的自由轨道点拟合，避免用待验证轨迹反过来确定目标。两段均采用已有 `.992^dtMs` 阻尼、125ms 积分核、2.5rad/s 轨道角速度，以及随距离变化、上限 `.035` 的弹簧加速度。误差和两种力的残差保存于 [逐点 fixture](../../tests/recording/fixtures/glass-attraction-motion.json)。

带 Lentil 的样本先吸附、穿入目标，tick 383871 后转为自由轨道；第一次命中的游戏时钟为 17018933.295ms。tick 383895→383896 再次朝怪物加速，后端点为 17019935.583ms，距离首次命中 1.002 秒；此前一原生步仍在一秒内。无 Lentil 样本同样在穿入目标后立即返回轨道。若只保留吸附距离与 0.2 秒目标保持、忽略目标冷却，相同初态的运动误差分别超过 249 和 255 单位，无法解释录像。

## 服务端修复与验证

`update_petals` 对 Glass 的吸附候选和保持目标都检查已有 `contact_cooldowns` 的实际截止时间；冷却未结束的怪物不再提供吸附力。冷却过期的条目即使尚未被伤害阶段清除，也立即恢复资格。Lentil 继续使用共享范围计算，其他怪物仍可成为目标。实现复用原有空间查询和每目标冷却表，每个 Glass 候选只增加一次表查询。

`world_jungle_petal` 用真实世界步进重放两段 fixture：按原始游戏时钟推进、使用真实 Glass 和 Lentil 目录属性，在每个端点验证位置（容差 0.06）以及吸附目标的切换。另覆盖实际接触触发冷却、冷却期间选择其他怪物、保持目标失效及到期立即恢复。多目标优先级和其他怪物的相互作用没有由这两段录像识别，这些额外测试用于守住本地规则的边界。

复现离线证据：

```sh
python3 -m tools.recording.audit.jungle_dec12 data/local/recording/Glass \
  --spec docs/protocol/evidence/glass-6aaea4bf-recording-spec.json \
  --prefix /tmp/florr-glass
python3 -m tools.recording.audit.glass_motion \
  --entities /tmp/florr-glass-entities.ndjson \
  --wire-report /tmp/florr-glass-wire.json \
  --output docs/protocol/evidence/glass-motion.json \
  --fixture tests/recording/fixtures/glass-attraction-motion.json
ctest --test-dir build/world/native --output-on-failure -R '^world_jungle_petal$'
```
