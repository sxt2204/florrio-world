# World 性能基准

`world_benchmark` 使用当前 `data/maps/index.json` 中启用的真实地图、目录和规则，
直接运行正式 `WorldInstance`、`WorldRouter` 和 `Session`。默认不构建，不加入 CTest。

## 构建与运行

```sh
cmake -S . -B build/performance -DCMAKE_BUILD_TYPE=Release \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O3 -g -DNDEBUG' -DWORLD_BUILD_BENCHMARKS=ON
cmake --build build/performance --target world_benchmark --parallel 4

# 分别测量每张启用地图；固定种子，预热 200 tick，测量 1000 tick。
build/performance/world_benchmark --map all --players 0

# 玩家使用真实会话、初始配装、可靠输入、服务端投影及逐 tick 累计确认。
build/performance/world_benchmark --map garden --players 32
build/performance/world_benchmark --map garden --players 32 --moving

# 激活全部启用地图，经过正式 router.step 逐图推进，玩家进入指定主地图。
build/performance/world_benchmark --map garden --all-worlds --players 0
build/performance/world_benchmark --map garden --all-worlds --players 32
```

每个场景输出一行 JSON，可重定向为 `.jsonl`。`--seed` 控制主地图的随机种子；
`--all-worlds` 中其他地图沿用正式 router 的种子 1。`--ticks`、`--warmup` 可调整采样量；
`--min-seconds 20` 使测量同时满足 tick 数和至少 20 秒墙钟时长，适合外部采样。
默认采用当前规则中的模拟间隔；`--step-ms 30` 仅为基准覆盖步长，以便在正式配置改为
60 ms 后区分代码优化与降频的收益。JSON 的 `budgetMs` 为实际测试步长，同时记录规则版本和 hash。
比较相同模拟时长时，60 ms 场景的预热和计时 tick 数应取 30 ms 场景的一半。

## 测量口径

- `simulation`：单地图 `WorldInstance::step` 或全部激活地图的 `WorldRouter::step`。
- `projection`：所有玩家的 `Session::tick`，包含服务端快照编码。
- `receive`：服务端处理输入和确认的 `Session::receive` 累计耗时。
- `total`：整轮墙钟耗时，另外包含基准客户端的编码、响应解码和管理开销。
- 各分布包含平均值、P50/P95/P99、最大值和超过规则中模拟间隔的 tick 数。
- `firstStepMs`：导航预先准备好后的第一次模拟，包含首次生态填充；不包含地图加载与导航构建。
- `slowestTicks`：最慢五个 tick 的模拟、投影、进程 CPU 耗时及同 tick 世界事件计数；
  摘要整理在计时区间外。`begin/end/maxEntities` 用于识别生态规模变化。
- `aliveFraction` 和 `respawns` 校验玩家负载。死亡后通过普通重生队列继续，
  不增加生命值或修改战斗规则；默认原地攻击，`--moving` 改为连续转向移动。

玩家在普通出生区聚集，因此多人结果代表拥挤场景。每个逻辑玩家使用一个物理会话并及时确认，
避免未确认投影积压触发背压，误把负载降低当成性能改善。

基准使用独立的内存 SQLite，正式拾取、击杀、检查点等处理器仍然接入；
它不测磁盘提交延迟、HTTP/WebSocket 传输、慢客户端或原客户端渲染。
所有场景应串行运行，采样器附加期间的结果应与无采样计时分开。

## macOS 调用栈

```sh
dsymutil build/performance/world_benchmark
build/performance/world_benchmark --map sewers --min-seconds 30 > sewers.jsonl &
benchmark_pid=$!
```

看到标准错误输出 `measuring ...` 后，在进程退出前采样：

```sh
sample "$benchmark_pid" 10 1 -fullPaths -file sewers.sample.txt
wait "$benchmark_pid"
node tools/performance/sample-summary.mjs sewers.sample.txt --root 'WorldInstance::step'
node tools/performance/sample-summary.mjs sewers.sample.txt --root 'WorldInstance::mob_summon'
node tools/performance/sample-summary.mjs sewers.sample.txt --root 'WorldInstance::step' --json
```

汇总器默认只取第一个线程，`--root` 可限定调用子树；同一函数在递归栈中的 inclusive
计数只计算一次，并校验所有 self 计数之和。inclusive 占比包含子调用，不能相加。

首次完整实测见 [2026-12-10 报告](../../reports/world-performance-2026-12-10.md)。
修复与 60 ms 复测见 [性能修复记录](../../reports/world-performance-fixes-2026-12-10.md)。
