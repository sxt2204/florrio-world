# World Tick 剩余热点与 CPU 利用率审计

2026-12-12，基线 `84dc335`，Release `-O3 -g -DNDEBUG`。
本轮检查已有空间查询优化之后仍然存在的路径，并补充可复现基准；未修改生产模拟或玩法。
之前已经修复的制导、Compass 磁铁检查、Factory 激光/毒圈等结果见
[前次 Mob / Petal 审计](world-ability-performance-2026-12-12.md)。

确认了两类独立问题：技能仍能在单张地图内产生乘积扫描和同步尖峰；
多图 worker 也可能因为按地图顺序处理同步回调而等待，出现 CPU 使用少但整轮 tick 很慢。
降低技能判定频率或单纯增加 worker 数都不能同时解决这两类问题。

## P1：同步回调把多地图计算重新串行化

[`WorldRouter::Workers::step`](../server/app/world_router.cpp#L27) 为每张地图提交一个任务。
worker 的 [`callback_done_.wait`](../server/app/world_router.cpp#L47) 同步等待调用线程返回结果；
调用线程却只处理当前地图的回调，直到该地图整个 step 完成，才处理下一地图
（[`75–98 行`](../server/app/world_router.cpp#L75)）。
因此，前一地图在回调之后继续计算时，后面地图即使只请求一个极快的只读结果，也会卡住。

这可以由召唤物路径触发：不同主人召唤物验证目标时，
[`summon_target`](../server/world/combat.cpp#L1074) 查询 squad。
缓存只在各阶段内按主人去重，仍然可能每 tick 在 AI 和接触阶段各调用一次。
正式 host 总是安装 [`squad_handler`](../server/net/host.cpp#L143)，
其 [`Sessions::reward_squad`](../server/app/social.cpp#L112) 是只读查询。

新增 `world_callback_benchmark`，八张独立地图，每图 2,000 个 Baby Ant、32 个远处 Honey，
两名不同主人各有一只保留敌方召唤物目标的 Baby Ant。
它们先查询 squad，再进行后续昂贵 Honey 判定。
有处理器的一臂返回空列表，无处理器的一臂采用同样的“彼此不属于同一 squad”结果。
回调没有数据库、I/O 或刻意延迟。三轮，每轮预热 10、测量 100 tick：

| worker 上限 | 空 squad 回调 | 墙钟均值 ms | 进程 CPU 均值 ms | 有效用核 | P95 ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 1（串行） | 无 | 38.363 | 36.507 | 0.951 | 42.362 |
| 1（串行） | 有 | 40.314 | 38.053 | 0.947 | 48.882 |
| 8 | 无 | 9.368 | 45.138 | 4.818 | 11.829 |
| 8 | 有 | 36.433 | 41.729 | 1.145 | 44.340 |

相同 8 worker 下，计算量没有增加到四倍，墙钟却约为 **3.89 倍**。
12 次运行的八个最终世界摘要完全一致；有回调时每次运行恰好 3,520 次，
即 `4 × 8 × (10 + 100)`，包括预热。逐 tick 实体数也一致。
这证明了可复现的调度等待，不是用“没有运行目标逻辑”的空场景冒充并行提升。
夹具故意让回调出现在计算前段，以暴露损失上界；未测线上发生频率。

优先改进方向是把稳定的只读 squad 数据在地图 step 前准备成不可变快照，
供 worker 直接查询，再验证同 tick 数据可见性。
保留拾取、奖励、检查点等写入操作的既有顺序和同步返回语义。
不能直接让所有回调乱序执行，也不能让 worker 并发访问共享 Sessions / SQLite。

## P1：Missile 发射和链式 Lightning 的同步尖峰

[`Missile 自动瞄准`](../server/world/petal_abilities.cpp#L705) 在每个花瓣发射时复制并扫描全图。
每个候选先查 profile、地下状态、归一化方向和 `acos`，之后才检查距离。
同一分支还服务于其他非 Mecha Missile 的发射类花瓣；本轮定量测量的是 Common Missile。

[`spawn_lightning`](../server/world/combat.cpp#L735) 对每次 bounce 都全图 `for_each`，
profile / 阵营 / 免疫判定先于坐标范围淘汰。
即使调用方已经传入合法 `first_target`，第一跳也先做完整扫描，再覆盖结果。
这是一条共享路径，Magic Eye、Battery 和多个 Mob / Petal 的电击入口都会经过它。
本轮用 Magic Eye 的七跳链验证触发开销，不据此声称所有电击入口成本相同。

4,000 背景实体，32 名玩家，同时装备并按住攻击；预热 100、测量 200 tick、重复三轮：

| 场景 | 全部 tick 均值 ms | 全部 tick P95 ms | 触发 tick 均值 ms | 触发 tick CPU 均值 ms | 每轮触发 tick / 最大同 tick 动作数 |
| --- | ---: | ---: | ---: | ---: | --- |
| 每人五枚 Common Missile | 3.742 | 4.091 | **57.794** | **57.540** | 2 / 160 次发射 |
| 每人一枚 Magic Eye、七个近处目标 | 5.481 | 8.464 | **48.281** | **47.609** | 6 / 224 条电弧 |

Eye 每人一 Eye、一 Magic Leaf、三 Basic，遵守非叠加规则，法力实际存在并恢复。
目标静止且不会死亡，保持每轮 1,344 条电弧；Missile 每轮 320 次发射。
事件计数在 step 计时外完成。触发列是发生放电/发射的整步耗时，包含其余模拟，
不是函数自身耗时。少量同步触发样本不能推断线上 P99 或触发概率，
但足以证明全体均值与 P95 会隐藏超过 30 ms 的计算尖峰。

优先复用阶段内空间查询，先取范围候选，再保留精确角度、地下状态、阵营和免疫判定。
Lightning 必须保留每跳最新生命值、目标/弹体类别、Battery 的中心到边缘及边缘到边缘距离，
还有原实体顺序与等距优先级；不能预先固定整条链的目标集合。
仅把 `snapshot` 换成 `for_each` 仍会保留主要的乘积扫描。

## P2：没有目标时仍然持续全表查找

以下场景均有 4,000 背景实体，预热 100、测量 200 tick、串行三轮。
花瓣为 32 人，Mob / Honey 为 64 个来源。数值为三轮对应摘要的中位数。

| 分支 | 对照墙钟均值 ms | 活跃墙钟均值 ms | 对照 CPU 均值 ms | 活跃 CPU 均值 ms | 活跃 P95 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Magic Eye：不攻击 / 攻击但无目标 | 3.421 | 9.180 | 3.324 | 8.995 | 10.696 |
| Honey：惰性地面 Basic / 放置 Honey | 2.942 | 15.595 | 2.915 | 15.376 | 18.367 |
| Silverfish：持袋 / 有战斗目标但找不到袋 | 2.312 | 4.485 | 2.296 | 4.446 | 5.464 |
| Fire Ant Burrow：Shock 跳过 AI / 未触发但正常工作 | 2.181 | 4.783 | 2.169 | 4.737 | 5.610 |

- **Magic Eye**：[`1202–1215 行`](../server/world/petal_abilities.cpp#L1202) 只有成功放电才设置
  `ability_timer` 和消耗法力；无目标时每 tick 重新进入全图 Lightning 搜索。
  不能因为有一秒激活参数，就认为空搜每秒只发生一次。
- **Honey**：[`1669–1683 行`](../server/world/mob_ai.cpp#L1669) 每个符合条件的 Mob，
  每 tick 遍历全部放置 Honey，再做范围判断，即使早已持有普通目标也执行。
  `honey_targets` 虽然只收集一次，后续仍为 `符合条件 Mob 数 × Honey 数`，
  内部还反复查 profile、目录属性和 Body。
  两臂背景均为未受 Shock 的静止 Baby Ant，确保进入 Honey 判定；全部 Honey 均在范围外。
- **Silverfish**：[`2120–2136 行`](../server/world/mob_ai.cpp#L2120) 有战斗目标而无携带物时，
  每 tick 扫描所有 profile 寻找同阶、未被携带的 Garbage；后面的逃跑分支也要先支付这段成本。
  无战斗目标时会提前退出，不能用于复现此热点。
  两臂保留有效目标；对照袋子仍计入实体，且计时结束前不允许进入其十秒 Fly 生成阶段。
- **Fire Ant Burrow**：[`323–350 行`](../server/world/mob_ai.cpp#L323) 未触发时每 tick 全图检查友方目标，
  而且在实体类别过滤之前就调用 `store_.find`。
  Shock 对照同时跳过普通 AI，所以表中差值并非该扫描函数的独立耗时。

放大同一路径，预热 100、测量 150 tick，重复三轮：

| 场景 | 对照墙钟均值 ms | 活跃墙钟均值 ms | 活跃 CPU 均值 ms | 活跃 P95 ms | 活跃超过 30 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| 8,000 背景、64 名玩家的 Magic Eye 空搜 | 8.247 | **35.336** | **34.929** | 40.595 | **450 / 450** |
| 4,000 背景、128 个放置 Honey | 2.941 | 26.803 | 26.706 | 28.689 | 35 / 450 |

这些阶段在单张地图内串行执行。Eye 放大场景的进程 CPU 与墙钟接近，
说明一个核在计算；在报告十个硬件线程的机器上，整机 CPU 看起来仍可能很低。
增加跨地图 worker 无法拆分这段工作。

应分别使用阶段内附近目标、Honey 子集空间索引、可拾取 Garbage 索引和友方候选查询。
保留即时发现新目标的行为，优先减少每次判定的工作量；
额外限制扫描频率会改变响应时机，不能当作等价优化。

## P2：密集 Web 在空间索引里互相成为候选

[`refresh_web_slow`](../server/world/combat.cpp#L877) 和
[`update_ground_petals`](../server/world/combat.cpp#L935) 虽然已经查询四叉树，
[`rebuild_index`](../server/world/world_instance.cpp#L1579) 却把所有存活实体都放入索引，包括网自身。
查询每张网后，先查 profile / 距离 / 共享生命，再过滤非 Mob / Player。
大量网重叠时，两阶段都会逐网遍历其他网，形成局部 `W²` 候选处理。
这与之前修复的“逐技能整图复制”不同，普通稀疏场景不明显。

4,000 背景实体，地面 Electric Web 半径 60，无附近有效目标，无伤害和到期；
预热 50、测量 150 tick，三轮：

| 网数量 | 分散墙钟均值 ms | 重叠墙钟均值 ms | 分散 CPU 均值 ms | 重叠 CPU 均值 ms | 重叠 P95 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| 64 | 2.725 | 3.285 | 2.714 | 3.222 | 4.369 |
| 256 | 2.869 | 7.475 | 2.861 | 7.447 | 8.495 |
| 512 | 3.042 | **20.524** | 3.034 | **20.374** | 21.680 |

完全重叠是密度压力夹具，不代表正常地图会保有这么多张网。
该结果补充了前次审计没有独立压测的高密度网场景；不包含真实受击目标、伤害结算或批量到期成本。
可以建立只含可受影响身体的阶段索引，避免无关 Petal / Projectile 进入候选，
并复核共享生命部位、减速最小值和 Electric Web 伤害合并语义。
仅提前做类别过滤能减少查树，但查询仍返回 `W²` 个无用候选。

## 已确认但尚未独立计时的风险

- [`Stick / Magic Stick 召唤`](../server/world/petal_abilities.cpp#L901) 调用 `spawn_mob_near` 时没有传入放置索引；
  部分 [`on-break 召唤`](../server/world/world_instance.cpp#L1200) 也可能走默认空索引。
  [`free_near`](../server/world/spatial_constraints.cpp#L117) 堵塞时最多检查 2,178 个落点，
  每个可达落点的 [`position_available`](../server/world/spatial_constraints.cpp#L91) 都可能遍历全部 Body。
  与此前白蚁撤离同属失败落点搜索风险；本轮未构造真实 Petal 堵塞触发，不沿用撤离的毫秒数据。
  建议召唤阶段复用放置索引，并在成功生成后立即更新。
- Compass 的逐 tick Magnet 扫描已经修复；寻找高阶 Mob 的周期性全图查询仍保留，
  同步装备可能让周期对齐。本轮没有单独提取这个周期的触发成本。
- 轨道布局、非叠加判断和玩家属性仍多次遍历全局 `petal_slots_`。
  这是玩家规模的共享成本，不应全部归因于某一个特殊 Petal。

## 真实地图与 CPU 测量边界

`WorldRouter` 目前以整个 `WorldInstance::step` 为任务粒度，所有地图完成之后才转图、处理白蚁巢等。
[`Host::advance_world`](../server/net/host.cpp#L184) 之后逐连接执行 `Session::tick` 和 deliver，
投影仍在主线程串行执行。
因此要同时观察最慢地图、回调等待、模拟 CPU 和投影 CPU；
线程数与整机平均 CPU 都不能独立代表 tick 容量。

使用当前八张启用地图、种子 1、30 ms 模拟/发布间隔，预热 200、测量 300 tick，
每种配置串行重复三轮。自动模式解析为上限 10，实际创建 8 个 worker：

| 负载 | 实际 worker | 模拟墙钟均值 ms | 模拟 CPU 均值 ms | 模拟有效用核 | 模拟 P95 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| 八图、无玩家、串行 | 0 | 37.981 | 37.674 | 0.992 | 40.673 |
| 八图、无玩家、自动 | 8 | 9.742 | 50.116 | 5.105 | 12.255 |
| 八图、64 人均匀分配、随机移动、mixed 五槽 | 8 | 14.523 | 66.082 | 4.550 | 18.334 |

无玩家的六次运行最终各图摘要全部一致，实体总数均为 25,152 → 26,062；
串行三轮 900/900 tick 超过预算，并行三轮为 0/900。
这说明当前线程池在这些没有前置高频查询的自然生态负载中确实能并行，
不能把回调夹具的 1.145 核泛化为所有线上场景。
并行累计 CPU 高于串行，可能包含调度和核性能差异；这里关注的是相同结果下墙钟缩短。

64 人场景每图初始 8 人、共 320 个装备槽，全部 64 人实际移动，
存活比例为 0.999687，每轮发生 6 次正常重生。
投影墙钟均值 **8.886 ms**，投影 CPU **8.790 ms**，约 **0.988 核**；
它消耗的单线程时间不会因为增加地图 worker 而缩短。
基准整轮均值 **23.679 ms**、P95 **28.152 ms**，三轮模拟超时 6/900，整轮超时 27/900。
整轮还包含基准客户端的解码、确认等开销，不是原样的 Host cycle 计时。
该基准使用内存 SQLite，没有真实网络和慢客户端；仍不能据此承诺线上容量。

多人投影若要利用更多 CPU，应先形成可共享的只读世界视图，再考虑独立的编码任务，
保留每个 Session 的 wire handle、可靠序列、背压和社交状态的所有权与提交顺序。
直接并发调用当前 `Session::tick` 会触碰共享状态，不能作为简单的线程数调整。
CPU 阶段很短时，`std::clock` 的采样成本和精度会主导比值；
无玩家的空投影不用于计算有效用核。

## 复现与验证

新增/扩展内容：

- `world_ability_benchmark`：Eye、Missile、Honey、Silverfish、Fire Ant Burrow、稀疏/密集 Web，
  以及触发 tick、进程 CPU、动作计数和状态校验。
- `world_callback_benchmark`：通过真实 Router 复现只读回调等待；逐 tick 数量、回调次数与最终状态摘要校验。
- `world_benchmark`：补充 `simulationCpu`、`projectionCpu`。

构建与运行说明见 [`tools/performance/README.md`](../tools/performance/README.md)。例如：

```sh
cmake -S . -B build/performance -DCMAKE_BUILD_TYPE=Release \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O3 -g -DNDEBUG' -DWORLD_BUILD_BENCHMARKS=ON
cmake --build build/performance --target world_ability_benchmark world_callback_benchmark world_benchmark --parallel 4

build/performance/world_ability_benchmark --scenario petal-eye-search \
  --background 8000 --sources 64 --warmup 100 --ticks 150
build/performance/world_ability_benchmark --scenario petal-missile \
  --background 4000 --sources 32 --warmup 100 --ticks 200
build/performance/world_ability_benchmark --scenario honey-search \
  --background 4000 --sources 64 --warmup 100 --ticks 200
build/performance/world_ability_benchmark --scenario web-dense \
  --background 4000 --sources 512 --warmup 50 --ticks 150

build/performance/world_callback_benchmark --threads 8 --callbacks 0
build/performance/world_callback_benchmark --threads 8 --callbacks 1
```

本地原始证据在忽略目录 `reports/local/world-ability-followup-2026-12-12/`：
`repeats.jsonl`（36 次）、`scaling.jsonl`（12 次）、`web.jsonl`（18 次）、
`callbacks.jsonl`（12 次）与 `real-worlds.jsonl`（9 次）。
所有计时基准串行运行；编译和测试也未与正式计时并发。
表格分别取三轮均值、CPU、P95 等摘要的中位数，不是合并样本的百分位。
最大墙钟值和偶发超时还可能包含系统调度，不能全部归因为技能；
这里用重复对照、同 tick 动作计数和进程 CPU 支持计算热点结论。
有效用核为每轮累计进程 CPU / 累计墙钟，表中再取中位数；不是整机占用率。

已有优化的控制场景也重测：64 枚制导弹 **2.828 ms**（CPU 2.804），
32 人五槽 Ultra Compass **4.157 ms**（CPU 4.125）；各三轮共 600 tick 均未超过 30 ms。
这些当前结果不支持继续把旧报告修复前的 20 / 29 ms 当作现状。

本轮构建和回归验证结果在检查完成后补入。
