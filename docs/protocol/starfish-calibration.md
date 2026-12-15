# Starfish 旋转与回血校准

2026-12-15。以 Ocean-2 原始实体记录、视频及两版原 client 为依据。
本次修正了先前把协议朝向当成最终画面转角、以及沿用 wiki 40% 回血率的问题。

## 协议角度与画面转速

录像使用 `reference/367f7f58/client.wasm`，SHA-256
`0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10`。
WABT 反汇编中的 Starfish 绘制函数 `f6371` 除了按 HP 收缩各肢体，还会读取
mob state 的 bit0/bit1，分别缓动攻击权重 `a`、防御权重 `d`：

```text
blend = 1 - exp(-0.02140049663632394 * frameMilliseconds)
a += (aggro - a) * blend
d += (defensive - d) * blend
localAngle += (5*a - 2*d) * frameMilliseconds / 1000
```

这里 `blend` 等价于 `1 - pow(0.7, frameSeconds * 60)`。这是对原 WAT 的转写，
不是原始服务端源码或运行时追踪。

当前 `reference/52618cae/client.wasm` 的 SHA-256 为
`049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`。
对应绘制函数 `f7408` 仍按 HP 绘制、缓动肢体，但已经没有上述状态旋转。
外层 `f1558` 使用 transform 的插值角度，`f994` 做 120ms 最短角插值。
因此沿用旧录像的 wire angle 会丢掉原先由客户端叠加的高速旋转。

| 状态 | Ocean-2 基础 wire 转速 | 旧客户端稳定附加值 | 当前投射的合成转速 |
| --- | ---: | ---: | ---: |
| 0，空闲 | +0.2 rad/s | 0 | +0.2 rad/s |
| 1，追击 | +/-0.3 rad/s | +5 rad/s | +4.7 或 +5.3 rad/s |
| 3，有目标回血 | 0 | +5-2 rad/s | +3 rad/s |
| 2，失去目标仍回血 | 0 | -2 rad/s | -2 rad/s |

服务端维持原来的追击旋转方向，并补上两个缓动权重的贡献，仍由当前原客户端渲染；
没有改 Wasm 或增加绘图。状态切换保留缓动，服务器 tick 与历史视频 render frame
的积分相位可能有小差异。

视频交叉检查使用
`data/local/recording/Ocean-2/canvas/3e7bdaf3-368e-46fe-b1c0-d3571b142fdb.webm`
的约 11.7–16.7 秒，对应录像相对时间约 107.4–112.4 秒。Mythic Starfish
接近、受伤、收肢回血及再追击均可见。回血时画面仍转动，与 wire angle
保持 54397 不矛盾。

## 回血与状态

[复核产物](evidence/starfish-calibration.json) 保留了 44 个精确 sequence/offset
样本的原始 record hex、同帧 field85 时钟及状态。复核只解码这些已确认的记录，
不声称完整回放整个世界，也不使用收包时间拟合模拟速度。

| 样本 | tick 区间 | 按服务器时钟拟合 |
| --- | --- | ---: |
| Mythic `0x538738` 无减疗恢复 | 521975–522040 | 0.333653 maxHP/s |
| Legendary `0x53a292` 无减疗恢复 | 523280–523315 | 0.333230 maxHP/s |
| Mythic `0x538738` 追击基础角度 | 521945–521955 | -0.299960 rad/s |

两段恢复的最大拟合残差分别为 0.001621、0.002153 maxHP，接近血条 byte 量化误差。
配置改为每秒最大 HP 的 1/3；这是录像拟合，不能称为恢复了官方服务端常量。
英文 wiki 的 40% 与这两个无减疗窗口不符。

低于半血进入防御，超过半血仍锁存，到满血的同次更新退出；完整减疗阻止防御。
`0x5220e7` 的 tick526400 state3 → 526405 state2 → 526450 state0
证明目标死亡后仍继续回血。该样本有 effects6，只用于状态验证，不参与无减疗速率拟合。

复核命令：

```sh
python3 tools/recording/audit/starfish.py --output docs/protocol/evidence/starfish-calibration.json
wasm2wat reference/367f7f58/client.wasm -o /tmp/starfish-old.wat
wasm2wat reference/52618cae/client.wasm -o /tmp/starfish-current.wat
```

原生测试 `world_ocean_jungle_behavior` 覆盖有目标与无目标回血、合成转速、恢复攻击、
初次退走冲量和持续退走速度。精确 Dandelion 命中层数与 Super+ 抗性仍沿用既有约束，
本次录像没有新增高稀有度的独立测量。
