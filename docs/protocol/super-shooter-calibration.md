# Super+ Hornet / Wasp：预警、旋转放刺与繁衍

2026-12-19。依据 `Garden-SuperHornet` 和 `Super-Wasp` 的原始 WebSocket 帧，
校准 Hornet、Wasp、Mecha Wasp 的 Super 及以上共用策略。预警接入原 client 的
`mob_state`、真实挂载实体与 `attached_source`，没有新增客户端绘图。

这里取代旧实现的「五只一批」「三个 24 发环形齐射」「固定圆心移动」和 Mecha
固定 Ultra 子代。Super Wasp 是两只存活后代上限的观测依据；将其用于 Hornet、
Mecha Wasp、Eternal、Unique 是本次要求的统一策略，不代表录像中观察到了这些谱系。

## 来源与边界

| 录像 | 原始 build | 母体 handle | 可复核样本 |
| --- | --- | --- | --- |
| Garden-SuperHornet | `367f7f58cf1d58cdab9c5375804f83d84adb471f` | `8924250` | [Hornet 夹具](../../tests/recording/fixtures/super-hornet-special.json) |
| Super-Wasp | `b7216fcfdce20df7d438dec9bec4a7284e66f6f3` | `511938469` | [Wasp 夹具](../../tests/recording/fixtures/super-wasp-special.json) |

两个 `events.ndjson` 的 SHA-256 分别是：

```text
Garden-SuperHornet b655bfb07f93da7b28e42893c93671a6a78a7167ca9560002ad2d5a3408a8150
Super-Wasp        9625e21917d42f6345c14dc7402f597d0c9711439dfc21145304ceca8e94d171
```

时长来自原生单调时钟，连接各自维护 codec。夹具保留物理 connection、sequence、
tick、记录 offset；只对同 shard / epoch 的同一完整 generation handle 合并不同
tick 的观测，没有把多个 socket 当成独立实验。首次可见不是出生，离开视野也不是死亡。

Wasp 录像属于 **b7216fcf**，不能按 DEC04 解码。历史 schema 未包含其单调时钟，
本次直接从原 `client.wasm` 重新识别：`monotonic_milliseconds=46`、
`attached_source=84`、`petal_owner=85`、`mob_state=86`。

## 原生预警

| 阶段 | `mob_state` 位 | 保留 aggro 后 | 原 client 行为 | 工作时长 |
| --- | --- | --- | --- | --- |
| 繁衍前摇 | `0x02` | `3` | 触角振动 | 0.8 s |
| 旋转前摇 | `0x04` | `5` | 母体挂载刺弹振动 | 2 s |
| 旋转中 | 无额外预警位 | `1` | 使用服务端朝向和真实刺弹实体 | 5 s |

两个前摇互斥。前摇保持朝向、关闭常规移动驱动，已有击退仍按原阻尼衰减，不能把
录像中少量残余位移解释成严格的位置冻结。普通射击前摇与恢复结束后才可进入特殊阶段；
旋转预警还等待普通挂载刺存在，使原客户端有真实的振动对象。

静态核对了录像两版及当前 `52618cae` 原 Wasm：

| build | 共用蜂类绘制函数 | 挂载刺辅助函数 |
| --- | --- | --- |
| 367f7f58 | f6475 | f1330 |
| b7216fcf | f6157 | f1325 |
| 52618cae | f7529 | f1101 |

三个类型 11 / 56 / 71 均走同一蜂类绘制函数。触角路径读取母体 state 的 bit2；
刺弹路径从真实 `attached_source` 解出母体，读取 bit4。仅填写 `petal_owner` 不足以
触发刺弹振动，也不需要新造 projectile flags。
[哈希、分派关系和指令范围](evidence/super-shooter-native/native-warning-evidence.json)
及同目录摘录可复查。此项是原二进制静态证据，没有声称执行过浏览器画面验收。

Hornet 首次前摇从 tick1151113 到1151180，约2.0244s；Wasp 三次完整前摇测得
2.0034 / 2.0164 / 2.0087s。均采用2s阈值和模拟 tick 量化。

## 旋转与放刺

旋转朝向持续增加 **3 rad/s**，保持约 **5 s**。Wasp 11 个相邻样本给出
2.99976–3.00058 rad/s。每个模拟 tick 创建一枚独立的低一级刺，下一 tick
释放同一 handle，再创建下一枚；结束时释放最后一枚待发刺，不留永久挂载种子。
Garden tick 约30ms，Wasp约38ms，证据支持逐 tick 放刺，不能据此声称固定30ms定时器。

Super 的附加刺半径88，挂载本地位置 `(-260,0) = (-2/3 × 390,0)`；普通 Super
尾刺半径143，正常伸展到 `(-611,0)`，在前摇和旋转中独立存在。附加刺不消耗普通尾刺。
Hornet 原生 projectile type2，Wasp type7，Mecha仍用type11及已有原生制导逻辑。

释放使用母体**上一 tick 的位置、当前朝向的反方向**；世界发射口距为
`1.2 × 母体半径 + 刺弹半径`。挂载本地偏移与世界发射口是不同阶段的量。
Super Hornet 的发射口距556，刺弹从2000向600巡航衰减，保留率为`.992/ms`，
惯性位移为`v × .125 × (1 - decay)`。首枚刺的四个飞行端点回归误差小于0.1。
Wasp 首次离体后相对当前母体的640–676偏移还包括首 tick 飞行与母体后坐，不能改成260。

Wasp 的曲线时钟从短暂挂载时开始，频率沿用**刺弹所属低一级尺寸**的规则。
夹具中 tick48219816→48219817，`300/240`的频率给出约0.00645位置误差、
预测朝向53694.22（原帧53694）；若按母体390计算，误差约0.8394、朝向53554.38。

圆形位移来自逐发向前的后坐与原阻尼，移除固定圆心、轨道半径和额外绕圈驱动。
第一旋转 tick 只挂载种子；下一 tick 首次放刺时才施加特殊后坐。Hornet 干净窗口的
26 次反演冲量沿当前头朝向约400.65–475.20，垂直残差约−1.55–1.42。
运行时采用400–480的范围，均匀随机分布是本地选择，录像没有恢复随机数公式。
Mecha 的普通射击后坐仍使用已有参数；特殊旋转独立采用同一400–480策略。

## 后代繁衍

Wasp 母体511938469最初有 Ultra 子代525664517和515252718，完整记录均有
`petal_owner=511938469`。第一只在tick48219590死亡；母体在48219678进入state3，
到48219699只出生**一只**替补530222653，前摇约0.8370s。另一只初始子代仍存活。
第二只初始子代后来死亡；母体再次预警，但约0.784s后先死亡，没有完成这次出生。

这支持工作规则：**每父体最多两只存活的直属后代，逐只补位**。它排除了终生只能生两只，
也不支持一次生五只。子代死亡释放其父体的一个名额，无关野生个体、其他父体的子代、
孙代不占该父体名额。两只上限受视野限制，不能声称已证明所有地图、稀有度的全局上限。
自由移动的子代也投影原生 `petal_owner` 母体关系，不将它们误作挂载实体。

统一扩展为子代低父体一级：Super→Ultra，Eternal→Super，Unique→Eternal。
达到Super的子代也按自身两个直属名额继续繁衍，Ultra不启用该特殊机制。Mecha不再
将所有世代固定为Ultra。Garden五条选定连接未见 Hornet 的state3或子代；这个负面
结果仅限所查窗口，Hornet的繁衍上限采用Wasp工作规则。

## 本地调度与性能

精确冷却分布未恢复。当前选择旋转结束后10–15s冷却，出生完成后5s再检查空位；
满员时也等待下一次检查，初始计时从AI建立开始。旋转与召唤均准备就绪时优先旋转，
普通射击前摇/恢复可推迟开始。目标死亡或失效会取消特殊阶段并清理待发种子；
单纯距离脱离不打断已经开始的特殊阶段。这些属于有界重建选择。

放刺不使用按累计时间追赶的循环，因此每个母体每 tick 至多创建一枚特殊刺。
保留现有实体总量限制、刺弹TTL和空间索引。后代句柄在检查空位时清除死亡项，
每父体长期存活也不会积累全部历史后代。
逐发发射只引用母体并选择低一级属性，避免复制母体的接触冷却表和状态容器。

## 复现与验证

```sh
python3 -m tools.protocol.recognize reference/b7216fcf/client.wasm --output /tmp/super-wasp-spec.json
python3 -m tools.recording.audit.super_shooters --wasp-spec /tmp/super-wasp-spec.json
python3 -m tools.recording.audit.super_shooter_warnings --output-dir /tmp/super-shooter-native
python3 tools/behaviors/merge.py --check
cmake --build build/world/native --parallel 4
ctest --test-dir build/world/native -R 'world_super_shooter|world_behavior|world_factory_behavior|world_jungle_shooter' --output-on-failure
```

逐字节复查通过：Hornet 76条、Wasp 50条选定记录，全部命中已建立的记录边界；
分别核对292/401个直接存在的字段及对应原生时钟。审计不把夹具携带的历史状态
当作当前记录直接发送的字段，也不声称全量重放所有实体。

[native回归](../../tests/native/super_shooter_test.cpp) 覆盖三种蜂类、Super/Eternal/Unique、
两种原生预警、2s/5s时序、+3rad/s、独立普通挂载、下一tick复用释放、前一位置发射口、
逐发后坐、无强制轨道、每父体上限、跨世代繁衍、死亡补位和母体预警中死亡。
另用200ms tick检查有界发射，用真实Hornet/Wasp端点检查飞行积分。
未导出Eternal/Unique属性的种类仅在测试内复制Super属性来验证状态机，不新增生产数值。
