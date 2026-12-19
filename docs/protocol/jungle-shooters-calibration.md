# Jungle / Jungle-2：Wasp 与 Mantis

后续 Super Wasp 预警、旋转放刺和后代上限见[专项校准](super-shooter-calibration.md)；下文普通射击证据仍保留。

本轮将朝向、移动驱动、后坐和弹丸飞行分开校准，避免用身体速度方向推断瞄准方向。统计与逐点依据见 [Jungle shooters](evidence/jungle-shooters.json)、[Jungle-2 shooters](evidence/jungle-2-shooters.json) 和 [Wasp flight fixture](../../tests/recording/fixtures/jungle-wasp-flight.json)。较早的射击间隔见 [ocean-jungle-calibration.md](ocean-jungle-calibration.md)。

Jungle-2 使用 build `ecbdece7e3bb3115707365a1ca941ac2111d620c`，其记录定义见 [spec](evidence/jungle-ecbdece7-recording-spec.json)。速度和时序均采用原 client 所命名的单调时钟，不使用录像接收时间。统计窗口按 connection / epoch / generation handle 分开。

## 锁定范围与解除

原先射手仍沿用通用的 550 中心距离和六秒视野记忆。它们的侧移距离已经是 `500 + 双方半径`，因此身体较大、正在侧移或被发射后坐推开的射手会在自己的正常战斗位置耗尽记忆，突然停止追踪花朵。此前为了隔离运动而把测试中的 `aggro_radius` 改成 2000，掩盖了这个问题。

这次把取得目标和保持目标分开。运行工作值为 Mantis `16 × bodyRadius + targetRadius`、Wasp `21 × bodyRadius + targetRadius` 的中心距离；已经锁定时保持到这个距离的 1.5 倍。保持带内持续刷新锁定，越过外边界后立即解除，不再使用通用六秒宽限。死亡、隐身、钻地和安全区的原有有效性检查仍先于距离保持。

这些系数是有边界的重建拟合，不是 client 中恢复出的服务端常量。相邻 tick 证据见 [Jungle](evidence/jungle-shooter-locks.json) 和 [Jungle-2](evidence/jungle-2-shooter-locks.json)，每一点保留双方位置、状态、血量、原始 connection / sequence / offset / 游戏时钟。仅对选定的完整 generation handle 对齐各连接的 tick 余数，同 tick 坐标或状态有冲突时脚本会拒绝输出。

| 录像、实体 | 状态边缘 tick | 前一步 → 后一步中心距离 |
| --- | --- | --- |
| Jungle-2 Common Mantis `23240709` | 990528 → 990529，取得 | 670.368 → 667.028 |
| 同一 Mantis | 990780 → 990781，解除 | 985.669 → 999.761 |
| Jungle-2 Common Wasp `23869713` | 992735 → 992736，取得 | 644.980 → 642.033 |
| Jungle-2 Unusual Wasp `24316012` | 992843 → 992844，取得 | 789.810 → 780.616 |
| Jungle-2 Rare Wasp `19934565` | 1016877 → 1016878，取得 | 987.522 → 980.183 |
| Jungle-2 Common Wasp `22907381` | 997377 → 997378，解除 | 967.300 → 981.901 |
| Jungle-2 Common Wasp `10501674` | 997441 → 997442，解除 | 978.505 → 997.306 |
| Jungle-2 Unusual Mantis `16856486` | 998664 → 998665，解除 | 1168.703 → 1185.799 |
| Jungle-2 Unusual Wasp `14651014` | 997493 → 997494，解除 | 1172.159 → 1180.455 |
| Jungle Epic Mantis `6558669` | 546427 → 546428，取得 | 1232.658 → 1221.040 |
| Jungle Legendary Wasp `7539670` | 550701 → 550702，取得 | 1880.700 → 1873.453 |

Common Mantis 运行的取得/保持距离是 665/997.5（目标半径 25 时），Common Wasp 为 655/982.5；它们的正常侧移与约 50 单位的发射后坐不会再把自己推出锁定带。Unusual Mantis 和两只 Common Wasp 在取得目标约 2.2–2.5 秒后已解除，且解除时花朵仍存活，不支持旧的六秒视野记忆。取得与解除边缘来自不同体积、不同花朵速度，不能把相邻公开坐标当成严格的内部阈值夹逼；前后阶段的更新顺序、未显示的友军和远程激怒仍是混杂因素。高稀有度的精确系数及 Poo 对保持边界的作用尚未独立识别，运行继续使用现有 Poo 的视野缩放。

## 移动、转向和射击

| 行为 | 本轮运行值 | 证据范围 |
| --- | --- | --- |
| 远距离追击 | 300 units/s | Jungle / Jungle-2 的稳定主动窗口 |
| 追击与侧移分界 | `500 + shooterRadius + targetRadius` | 中心距离约 565–577 的切换；显式计入双方半径 |
| 分界内侧移 | 50 units/s | Wasp、Mantis 均有约 50 的切向运动 |
| 近身运动 | 继续侧移 | Mantis 在距离约 223 时仍侧移，没有支持大范围后退的样本 |
| 常态朝向 | 跟踪目标，独立于速度 | 侧移时头仍朝花朵；不施加未经识别的有限转头上限 |
| 运动响应 | 8/s | 本地积分拟合，不是恢复出的服务端代码 |
| Wasp 发射准备 | 0.2 秒，反向锁定瞄准 | 导弹从尾端发射；准备期间制动 |
| Wasp 总停留 | 从准备开始共 0.3 秒 | 包括准备和发射后的恢复 |
| Wasp 发射后坐 | 400 units/s 冲量 | 释放导弹的同一帧已出现位移，使用 `.992^dtMs` 阻尼 |
| Wasp 发射距离 | `1000 + 双方半径` | 本地工作值；只确认旧 620 太短，未识别精确外边界 |
| Wasp Epic / Legendary / Mythic 周期 | 1.4 / 1.2 / 1.0 秒 | 沿用较早录像拟合 |
| Mantis 豌豆 | 初速 2000、巡航 600；每轮三发，间隔 1/3 秒，周期 10/3 秒 | 下述六个短飞行窗口约束发射模型；后两发准确预测提前量仍未知 |

侧移样本包括 Mantis `17760540` 的 tick 991510：距离 516.903，速度与目标方向夹角余弦 -0.011，朝向误差约 0.002 rad；Wasp `24554548` 的 tick 1014491：距离 546.842，运动余弦 -0.035，朝向误差约 -0.009 rad。它们的移动方向近似切向，但身体朝向近似目标方向。

切换样本包括 Mantis `23240709` 从距离 567 的约 303 速度到距离 558 的约 238，以及 `17760540` 在 576.48 侧移、576.89 开始加速追击。Wasp `23869713` 在 566.31 时约 294、564.26 时约 222，另一侧在 567.52 开始追击。这些过渡速度包含惯性，不能把当帧速度当作驱动目标。

Wasp 准备时可以在一次更新中转过约 180°；释放沿用准备开始时锁定的方向。发射后身体恢复追踪目标，即使后坐仍在向反方向移动。Mantis 继续使用三发不同瞄准方向和护甲减益管线，不为其额外增加 Wasp 的后坐冲量。

## Mantis 豌豆与 burst 保持

[Mantis flight fixture](../../tests/recording/fixtures/jungle-mantis-flight.json) 保存 Common Mantis `23240709` 发出的六颗 type-6 豌豆。每颗均有首次完整变换、source owner、上一原生 tick 的怪物中心和连续 12 个位置；只对这些完整 generation handle 对齐连接的 tick 余数，同 tick 的坐标、朝向和血量有冲突即拒绝输出。首次可见本身不能证明出生；这里还要求首点等于上一 tick 的怪物中心加上一个原生发射步，其残差小于 0.01 units。

每步使用固定发射方向，推进 600，加上初始 1400 的发射惯性。惯性保留 `.992 ^ dtMs`，位置采用 `.125 × (1 - decay)` 核，与 Hornet、Wasp 的既有发射加速一致。豌豆从怪物上一步中心发出，无旧实现的 `bodyRadius + 6` 前置偏移。六个窗口共 72 个位置的最大拟合残差是 0.070 units；native 回归上限为 0.1，覆盖出生步和后续飞行。该发射物理在高稀有度继续使用相同模型，尚无独立逐点验证。

| 豌豆 | 首次完整变换 tick | 同步公开的怪物—候选花朵距离 |
| --- | --- | --- |
| `24216780`，该轮第一发 | 990539 | 661.637 |
| `23961932`，第二发 | 990551 | 697.240 |
| `19341274`，第三发 | 990562 | 748.283 |
| `23901880`，另一轮第一发 | 990754 | 696.536 |
| `22197858`，第二发 | 990767 | 832.203 |
| `25431444`，第三发 | 990779 | 970.606 |

第一发窗口约 662–699 的位置差异包含发射前后更新阶段；它们支持首发能越过旧的 620 中心门槛。Epic Mantis 的另一首次可见豌豆约在 1135 距离，尚未像上述 Common 六发那样独立证明出生，不能单独作为首发射程证据。第三发的 971 只证明已经开始的三连发仍可继续，不能倒推出开始新一轮的精确射程。

运行因此移除 Mantis 的通用 620 额外门槛，以现有目标有效性和保持范围约束射击。这样花朵在两发之间后退时不会取消尚未完成的 burst，大体积 Mantis 也能在自己的正常侧移距离射击。允许在整个保持带内开始新 burst 是当前工作重建，独立首发外边界仍未识别，不能把它当作原服务端已经确认的规则。

## Wasp 导弹

导弹使用原 client 的 type 7、attached source 和既有渲染。新挂载时位置是腹部后方 `2/3 × bodyRadius`；下一次变换更新延伸到 `47/30 × bodyRadius`。挂载计时从这个阶段开始，释放后不是从零开始的正弦相位。

运行模型将弯曲推进和直线发射惯性相加：

```text
ω = 300 / bodyRadius
phase = 挂载时长 × ω
curveAngle = sin(phase + ω × flightAge)         # 振幅 1 rad
drive = rotate(launchHeading, curveAngle) × 600
inertiaAtRelease = launchHeading × 1400
decay = .992 ^ dtMs
position += drive × dtSeconds + inertia × .125 × (1 - decay)
inertia *= decay
```

释放第一步保持直线角度；随后采用曲线相位。弹丸朝向是本步弯曲推进与衰减前直线惯性的合向量，不能始终等于曲线推进方向。初始总速度为 2000，惯性衰减后接近 600；旧的恒定 600 模型会漏掉发射加速和早期飞行距离。

角频率随体积变化：半径 30 / 36 / 57 / 90 / 150 / 240 对应 10 / 8.333 / 5.263 / 3.333 / 2 / 1.25 rad/s。这里保留的是对坐标的拟合，不声称恢复了原服务端积分器的全部实现。

逐帧回归使用 Unusual Wasp `13877324` 发出的导弹 `11189934`。挂载初点为 tick 991119，游戏时钟 32232.015012，局部坐标 `[-24, 0]`，对应身体半径 36。tick 991156 清除 attached source，时间 32233.149460，前一原生步为 32233.123061。fixture 保留释放至 991166 的 11 个自由飞行样本，避开 991167 的可见血量下降。

仅这个选定的完整 generation handle 将五条连接发布的不同 tick 余数对齐，逐点保留物理 connection、sequence 和原记录 offset，并检查同 tick 冲突及 source 一致性；它不是把所有实体或所有 connection 合并成一条状态流。释放前已有持续挂载观测与短腹部偏移，不能用任意首次可见记录替代这个起点。native 回归允许 2 units 的最大位置残差与大于 0.999 的朝向点积，用于容纳坐标量化和发布相位差异。

## 尚未确定的参数

Wasp 在距离约 642 和 781 已开始准备，足以否定旧的 620 发射门槛，但不能证明当前采用的 1000。Common / Unusual / Rare 的精确周期、Epic+ 预判速度、Mantis 第二和第三发的精确提前量、Mantis 发射边界，以及 Super Wasp 的召唤和旋转攻击调度仍未从这几段录像独立恢复。相关旧实现保留并标明限制，不用统计尾部充当原始常量。

## 复核

```sh
python3 -m tools.recording.audit.jungle_shooters \
  --entities /tmp/florr-jungle-Jungle-2-entities.ndjson \
  --cache /tmp/florr-Jungle-2-shooters.pickle \
  --output docs/protocol/evidence/jungle-2-shooters.json \
  --lock-fixture docs/protocol/evidence/jungle-2-shooter-locks.json \
  --pea-fixture tests/recording/fixtures/jungle-mantis-flight.json \
  --missile-fixture tests/recording/fixtures/jungle-wasp-flight.json
ctest --test-dir build/world/native --output-on-failure \
  -R 'world_(jungle_shooter|ocean_jungle_behavior)'
```

`jungle_shooter_test.cpp` 检查双方半径参与追击边界、近身侧移、朝向与运动独立、750 距离的 Wasp 准备、0.2 / 0.3 秒时序、释放同帧后坐，以及上述真实导弹轨迹。已有 `ocean_jungle_behavior_test.cpp` 的挂载、锁定瞄准、加速飞行和补弹回归也同步采用新的模型。

后续锁定回归使用原始行为数据，不再扩大测试中的警戒范围：Common/Legendary 在保持带持续九秒仍锁定、外边界解除、保持带不能重新取得、隐身立即解除，以及真实侧移和发射后坐持续九秒不会自行取消锁定。

Mantis 回归还检查真实生弹由上一步中心推进、初始发射加速、花朵退至 800/970 时三连发完成，以及六段真实原生 tick 飞行；既有跨稀有度三发瞄准与时序测试同步采用出生步后的加速速度。
