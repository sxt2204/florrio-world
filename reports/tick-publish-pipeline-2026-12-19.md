# Tick / Publish 流水线实现与 300 人实测

已实现本轮 Publish 与下一轮 Tick 重叠，正式服务端默认开启，使用
`--tick-publish-pipeline off` 可切回串行。地图模拟和投影共用原有受限线程池，
另增加一个常驻模拟协调线程。

最终代码在本机 300 人场景下，修改前平均循环为 **16.391 ms**，重叠模式为
**15.649 ms**，折算潜在吞吐增加 **4.7%**。同一新版二进制的串行对照为
15.804 ms，与重叠模式仅差约 **1.0%**，小于逐轮波动，尚不能确认本机该负载下有稳定吞吐收益。
冻结均值 **2.043 ms**，释放均值 **0.313 ms**；快照自有存储估算平均 **6.41 MiB**。
以下同时保留 CPU、尾部和状态时延成本。

## 实现与同步边界

```mermaid
flowchart LR
    A[模拟 N 完成] --> B[边界请求、转图、锻造结算]
    B --> C[冻结 N 的 AOI、引用与事件]
    C --> D[投影和编码 N]
    C --> E[按下一 deadline 启动模拟 N+1]
    D --> F[完成发布并释放快照 N]
    E --> G[模拟 N+1 完成]
    F --> H[进入下一次边界处理]
    G --> H
```

- **世界读取隔离**：每张需要发布的地图共享一份不可变 `WorldSnapshot`。复制观察者实际
  AOI、远处队友花朵、旧协议句柄和拾取动画目标等引用闭包，保留实体 generation、玩家状态、
  本轮事件上界及地图资源所有权。生产快照不重建全图空间索引，也不复制视野外的渲染数据。
  冻结读取通过 `WorldRead` 完成，不回退读取正在修改的世界。跨图社交投影使用相同快照。
- **转图**：路由所有权变更、转图提交、持久化和投影准备在模拟边界完成；正在模拟时拒绝
  直接转图或完成投影确认。网络回执也先进入边界队列，保持旧源场景退场、目标首帧和后续
  增量的顺序。转图期间保留回执门槛，目的地死亡、重生不会放宽该门槛；退场回执和旧输入
  不能确认或操纵尚未展示的目的地。重复转图操作继续使用原有幂等结果。
- **锻造**：所有到期尝试按到期时间稳定排序，在冻结前由会话线程结算一次；先提交库存、
  Unique 和冷却状态，再生成共享冷却投影并更新各地图的锻造类型。本轮发布与下一轮模拟
  都使用已经提交的状态；模拟线程不直接操作会话和数据库。
- **事件和慢客户端**：本轮游标固定在冻结上界，下一轮生成的事件留给下一次发布。没有投影
  额度的慢客户端不会迫使每份快照复制其全部历史区间；恢复投影后继续使用原有游标和补发机制。
- **有界并发与回调**：最多一轮异步模拟在途；共用线程池，投影由会话线程协助完成。
  即使所有模拟 worker 都在等待会话回调，投影仍能完成。模拟外部回调随后按原地图顺序
  在会话线程执行，避免并发修改会话或重复执行回调。
- **请求和关闭**：HTTP、游戏输入、回执和断线造成的权威状态变更在边界应用；每个游戏连接
  最多挂起一次读取。异步网络写和延迟探针保留原来的处理路径。关闭时加速尚未到 deadline
  的已排程模拟，完成回调、连接清理和奖励持久化，避免等待一个很远的未来 deadline。

主要实现见 [发布拆分](../server/app/publish.cpp)、[世界快照](../server/world/world_snapshot.hpp)、
[共享调度器](../server/app/world_router.cpp) 和 [Host 调度](../server/net/host.cpp)。
手动开发时钟仍同步推进，管理指标报告的是实际生效模式。

## 场景与方法

- Apple M2 Pro，10 个逻辑核，16 GiB 内存；arm64、macOS 26.7.3、AppleClang 21。
- Release，基准使用 `-O3 -g -DNDEBUG`，正式服务端使用 `-O3 -DNDEBUG`。
- 激活 10 个世界：9 张公共地图分别 33/34 人，另有一个无人的私有 Crystal Room。
  全部 300 人通过普通会话入场，分散在地图内部，持续随机移动和攻击。
- 每人五槽装备 Common Basic、Light、Missile、Pollen、Rose，共 1,500 个装备槽。
  保留自然怪物、伤害、死亡和普通重生，未提高生命值来维持人数。
- 模拟步长 50 ms，预热 100 tick，测量 300 tick，每种模式运行三次，交替、轮换运行顺序。
  规则发布间隔仍为 30 ms，该步长下实际每步发布一次，每次测量均发布 300 次。
- 无限速 12 次运行全部满足 300 人实际移动，入场重试为 0；存活采样比例
  98.10%–98.32%，测量开始实体数 31,019–31,132，单次最大实体数 36,055–36,360。
- 基准使用正式 `Sessions`、`WorldRouter` 和世界规则，数据库为内存 SQLite；客户端编解码
  在同一进程内执行，发布后及时累计确认。它不包含磁盘提交、实际网络传输和慢连接的成本。
- `before` 是实现前保存的二进制，仅为基准增加了 300 人上限及分散安全落点；
  `serial`、`frozen`、`overlap` 使用同一个最终二进制，分别隔离新版串行、冻结和跨轮重叠。
  所有计时均在构建、原生测试和消毒器测试结束后串行执行。

下表均值为三次运行均值的平均；“P99 中位数”是三次运行各自 P99 的中位数，
并非合并原始 tick 后得到的 P99。完整运行顺序、命令、二进制 SHA-256、进程 CPU
和峰值 RSS 保存在各组 `manifest.json`、`.jsonl` 和 `.resource.json` 中。

## 无限速吞吐对照

| 模式 | 循环均值 ms | P99 中位数 ms | 最大 ms | 超过 50 ms / 900 次 | CPU ms/循环 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 修改前 before | 16.391 | 29.931 | 87.806 | 2 | 65.542 |
| 新版 serial | 15.804 | 28.143 | 62.135 | 1 | 63.828 |
| 仅冻结 frozen | 17.800 | 46.676 | 126.904 | 6 | 71.328 |
| 重叠 overlap | 15.649 | 26.545 | 84.845 | 3 | 69.858 |

各次循环均值如下，便于评估运行间波动：

| 模式 | 第 1 次 ms | 第 2 次 ms | 第 3 次 ms |
| --- | ---: | ---: | ---: |
| before | 17.058 | 16.803 | 15.311 |
| serial | 16.169 | 15.911 | 15.332 |
| frozen | 15.633 | 18.069 | 19.698 |
| overlap | 16.679 | 14.123 | 16.147 |

吞吐倍率按 `串行循环均值 / 重叠循环均值` 计算。相对修改前为 1.047 倍，相对新版串行为
1.010 倍；这是本次样本的描述性结果，运行间波动不足以支持“稳定增加 4.7%”的结论。
超预算次数也没有显示稳定改善。

本机发布阶段比给定服务器场景短，冻结、协调和资源竞争消耗了大部分可重叠收益。
重叠模式的 Publish 墙钟时间增加，不能把它单独视作同等幅度的吞吐退化；其中一部分时间
与下一轮模拟同时发生。反过来，循环间隔改善也不意味着单个状态更早发布。

### 冻结、释放和等待

| 阶段 | 新版 serial 均值 ms | frozen 均值 ms | overlap 均值 ms |
| --- | ---: | ---: | ---: |
| Simulation | 11.072 | 12.567 | 11.986 |
| Publish（含以下控制、冻结、释放） | 3.978 | 4.457 | 7.766 |
| 发布串行准备 control | 0.629 | 0.653 | 0.598 |
| 冻结 freeze | 0 | 2.135 | 2.043 |
| 释放 snapshotRelease | 0 | 0.150 | 0.313 |
| 模拟等待会话回调 callbackWait | 0 | 0 | 0.152 |
| 发布后等待模拟 joinWait | 约 0 | 约 0 | 7.051 |
| 实际重叠 overlap | 0 | 0 | 5.085 |
| 状态年龄 snapshotAge | 15.048 | 17.022 | 20.773 |

重叠模式冻结阶段的 P99 中位数为 **3.669 ms**，最大 **18.940 ms**；释放阶段分别为
**1.410 ms** 和 **4.668 ms**。平均冻结约 2 ms 不代表每次都能在 2 ms 内完成。
冻结包括 AOI 选择和读取工作，其中一部分替代原来的投影成本，因此不能把冻结均值
直接全部加到旧版 Publish 均值上。

`snapshotAge` 从被发布模拟的开始计至其投影完成；重叠模式相对新版串行平均增加
**5.725 ms**。`total` 用于稳态吞吐比较。重叠基准结束时额外完成一轮模拟，不能直接
用不同模式的最终世界摘要判定一致性；相同步数的摘要和回调顺序另有原生测试覆盖。
串行 `simulation` 包含 `prepare_squads` 和同步收尾；重叠时记录异步模拟实际起止时间，
单阶段数值仅作观察，不据此宣称模拟算法加速。

重叠进程每轮 CPU 比修改前增加 **6.6%**，比新版串行增加 **9.4%**。
CPU 为全进程各线程累计时间，包含基准客户端编解码；重叠时无法按阶段正确分摊，
所以 `simulationCpu`、`projectionCpu` 输出 `null`，只比较总 CPU。

### 存储和峰值 RSS

| 模式 | 峰值 RSS MiB |
| --- | ---: |
| before | 216.22 |
| serial | 214.97 |
| frozen | 222.28 |
| overlap | 222.78 |

重叠快照平均保留约 **8,714** 个实体和渲染视图，自有存储估算平均 **6.41 MiB**，最大
**7.53 MiB**。三次运行中峰值 RSS 的最大值相对新版串行增加 **7.81 MiB**，相对修改前
增加 **6.56 MiB**。RSS 是不同进程的高水位，含分配器保留等成本；快照估算不含共享地图、
分配器头及全部运行时元数据，两者不能直接相减来计算泄漏。

## 固定 50 ms 节拍

使用同一最终二进制的三个模式，各运行三次。`total` 包含等待下次节拍的时间，
用于观察低平均负载下的额外成本。

| 模式 | 含等待循环均值 ms | P99 中位数 ms | 最大 ms | CPU ms/循环 | 峰值 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| serial | 55.291 | 66.342 | 249.782 | 73.630 | 210.45 |
| frozen | 54.963 | 58.943 | 101.317 | 74.999 | 212.22 |
| overlap | 53.847 | 63.834 | 138.269 | 74.745 | 210.44 |

重叠模式冻结均值 **2.101 ms**、P99 中位数 **4.099 ms**、最大 **23.465 ms**；
释放均值 **0.159 ms**，回调等待均值 **0.179 ms**。每循环 CPU 比串行增加约
**1.5%**。快照存储估算仍为平均 6.41 MiB；这一组进程 RSS 高水位相近，不能据此
推断快照没有内存成本，应结合上一组 RSS 和快照直接估算一起看。

这一组实际重叠均值仅 **0.149 ms**，大多数发布在下一 tick 的 deadline 前已经完成。
因此循环均值差异不适合用于推断饱和负载下的吞吐收益。`snapshotAge` 均值分别为
18.568、17.642、17.493 ms。

本机各模式工作耗时的均值均低于 50 ms，但存在明显尾部尖峰；当前记录不足以把这些
尖峰归因于单个模块。循环计时还受定时唤醒和调度影响，最终平均约 54–55 ms，
不能把这组结果表述为本机已稳定达到 20 Hz。

## 线上数据的解释与观测

给定服务器均值为 Tick 33.053 ms、Publish 23.388 ms、整轮 56.441 ms。
若两阶段成本保持不变且忽略冻结、串行准备和竞争，理想工作容量上界为
`56.441 / 33.053 = 1.708`，即约 **+70.8%**。有 50 ms 节拍上限时，
从约 17.72 Hz 恢复到 20 Hz 对应实际频率最多增加约 **12.9%**。
这两个数字含义不同，均不能作为本次实现的线上实测收益。

实际关键路径还包含串行准备、冻结和回调等待，可近似理解为
`控制 + 冻结 + max(模拟, 剩余发布)`，再加上调度和边界收尾。
给定 Tick P99 41.857 ms 只留 8.143 ms，观测最大值 45.072 ms 只留 4.928 ms。
本机冻结均值和尾部不能移植到目标服务器，需使用目标机新增指标核对是否仍有余量。

给定 32 个核心利用率之和为 283.7%，均值约 8.87%，相当于整机平均忙碌约
2.84 个逻辑核；它是整机数据，不是该进程的 CPU 归因。低平均利用率与等待屏障、
回调或串行投影可以同时出现，线程数达到配置上限本身不能推出吞吐能增加多少。

管理性能页和接口新增：

- `publishControl`、`snapshotFreeze`、`snapshotRelease`：发布准备、冻结与释放。
- `simulationCallbackWait`：模拟等待会话线程执行外部回调的时间，包含回调执行。
- `boundaryRequestWait`：HTTP、游戏请求、回执和断线等待边界的实际时间。
- `pipeline.enabled`、`snapshotWorlds`、`snapshotEntities`、`snapshotOwnedBytesEstimate`、
  `boundaryQueuePeak`：实际模式、快照规模和边界请求队列峰值。

已排程但尚未开始的模拟也属于在途步骤，因此请求等待可能同时包含等待下次 deadline
和该次模拟完成的时间。该等待可能影响输入或 HTTP 响应延迟，本次内存基准未测其网络
端到端分布；HTTP 集成测试覆盖了处理路径和指标样本。目标机应分别观察
`boundaryRequestWait` 与真实 RTT。

流水线下 `cycle` 表示本轮模拟开始到本轮发布结束的端到端时长，相邻轮次可以重叠。
是否达到 20 Hz 应看 `tickInterval` 和实际 tick rate，不能继续将 `tick + publish`
或 `cycle > 50 ms` 直接解释为没有达到节拍。

## 验证

| 验证 | 结果 | 日志 |
| --- | --- | --- |
| 完整 Release 原生测试 | 57/57 通过 | [native.log](data/tick-publish-pipeline-2026-12-19/validation/native.log) |
| Node 单元和 HTTP 集成测试 | 98/98 通过 | [node.log](data/tick-publish-pipeline-2026-12-19/validation/node.log) |
| ASan / UBSan 并发及冻结会话测试 | 5/5 通过 | [asan-ubsan.log](data/tick-publish-pipeline-2026-12-19/validation/asan-ubsan.log) |
| ThreadSanitizer 并发测试 | 2/2 通过，未报告数据竞争 | [tsan.log](data/tick-publish-pipeline-2026-12-19/validation/tsan.log) |
| ASan / UBSan 真实 300 人重叠场景 | 预热 100、测量 60 tick；300 人实际移动，60 次发布，通过 | [原始结果](data/tick-publish-pipeline-2026-12-19/validation/asan-300.jsonl) |
| 正式 host / 开发 host | 最终代码干净重建成功 | [build-production.log](data/tick-publish-pipeline-2026-12-19/validation/build-production.log) |

另通过协议生成一致性检查、管理页面 JavaScript 语法检查和 `git diff --check`。
ASan / UBSan 使用 `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`；
TSan 使用对应的 `-fsanitize=thread`。本机不支持 LeakSanitizer，ASan 运行设置
`detect_leaks=0`，没有据此宣称完成泄漏检测。消毒器结果与性能计时分开。

重点回归包括：冻结 AOI/引用闭包；实体槽复用；基线和增量记录逐字节一致；
下一轮模拟期间相机及事件游标保持本轮状态；线程池饱和；外部回调只执行一次；
锻造提交及冷却发布；旧转图回执；退场期间目的地死亡、重生及输入隔离；
未来 deadline 的关闭排空；以及 1/2/8 线程相同步数下的世界摘要、事件和回调顺序。
原有完整会话、NPC 和路由测试额外执行冻结模式。

## 复现和原始数据

```sh
cmake -S . -B build/performance -DCMAKE_BUILD_TYPE=Release \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O3 -g -DNDEBUG' -DWORLD_BUILD_BENCHMARKS=ON
cmake --build build/performance --parallel 3

python3 tools/performance/pipeline_compare.py \
  --before /private/tmp/florr-pipeline-baseline/world_benchmark \
  --world-threads 10 --rounds 3 --output /tmp/pipeline-unpaced
python3 tools/performance/pipeline_compare.py \
  --world-threads 10 --rounds 3 --paced --output /tmp/pipeline-paced
```

两条比较命令依次执行。`before` 路径是本次保留的修改前二进制，不由脚本重新构建；
未保留该二进制时，省略 `--before` 仍可对照同一新版的三个模式。
每种模式的完整公共参数为：

```text
--map garden --all-worlds --world-threads 10 --players 300
--distribute --spread --random-moving --loadout mixed
--step-ms 50 --warmup 100 --ticks 300
```

- [无限速汇总](data/tick-publish-pipeline-2026-12-19/unpaced/summary.json)
  / [命令、二进制身份与逐次资源记录](data/tick-publish-pipeline-2026-12-19/unpaced/manifest.json)
- [固定节拍汇总](data/tick-publish-pipeline-2026-12-19/paced/summary.json)
  / [固定节拍运行记录](data/tick-publish-pipeline-2026-12-19/paced/manifest.json)
- [源码身份、环境及验证配置](data/tick-publish-pipeline-2026-12-19/validation/environment.json)
- [基准使用说明及各指标口径](../tools/performance/README.md)
