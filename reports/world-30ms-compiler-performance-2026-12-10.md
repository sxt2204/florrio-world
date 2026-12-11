# 30 ms 模拟与编译优化对照

日期：2026-12-10。

## 配置与结论

模拟间隔从 60 ms 恢复为 **30 ms**，规则包版本为
`2026.12.10-parallel-30ms`。默认 `core::Intervals` 与正式规则一致。
发布间隔继续采用独立的 **60 ms**，每两个模拟 tick 投影一次。
地图并行线程池保持启用，跨图操作与投影仍在全部地图完成后执行。

正式构建保留 `-O3`。`-O3 -ffast-math` 和 `-Ofast` 均无法通过现有数值、
战斗和 AI 行为契约，因此此次仅作为独立实验构建。三轮实测总耗时观测下降
**3.5%–6.3%**，没有出现足以改变容量判断的较大提升，也不满足行为等价条件。

步长和弹簧参数仍属于当前规则记录的证据范围；30 ms 是 `LOCAL-CHOICE`，
原服可变调度策略尚未恢复。录像回归继续使用捕获的原生 dt。
此前 [60 ms 并行报告](world-parallel-performance-2026-12-10.md) 是历史配置结果。

## 环境与口径

- Apple M2 Pro，10 核，16 GiB，arm64。
- macOS 26.7.3，AppleClang 21.0.0 (`clang-2100.3.34.2`)。
- Release；三组均保留 `-g -DNDEBUG`，其余分别为 `-O3`、
  `-O3 -ffast-math`、`-Ofast`，未增加架构或 LTO 选项。
- 固定 seed 1，预热 200 tick，测量 1000 tick；每组推进 36.03 秒模拟时间，
  含计时外首次生态填充一步。每个场景重复三轮，逐轮轮换编译选项顺序。
- 八地图场景使用实际 8 个常驻 worker；单地图直接执行，不创建 worker。
- 每次计时均单独运行，不同时构建、运行其他基准或测试。
- 玩家沿用真实访客会话、普通配装和出生点，原地攻击；不提高血量或修改战斗规则。

基准现按正式 host 的发布间隔执行 `Session::tick`，记录 `publishMs` 和
`publishes`。每 1000 个计时 tick 发布 500 次。`projection` 分布涵盖所有模拟 tick，
因此不发布的一半 tick 只含计时开销；`total` 包括模拟、服务端投影、输入/确认，
以及基准客户端的编码/解码。内存 SQLite 无磁盘延迟，不含网络与浏览器渲染。

## 性能实测

下表取三轮**平均耗时的中位数**；P95/P99 也分别取三轮对应统计量的中位数。
快速数学构建的行为已有差异，耗时仅作实验观测，不能视为等价模拟的有效加速。

| 场景 | 编译选项 | 模拟 ms | 总耗时 ms | 总耗时观测下降 | 总 P95 ms | 超过 30 ms / 3000 tick |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 8 图，0 人 | `-O3` | 9.201 | 9.202 | 基线 | 11.728 | 1 |
| 8 图，0 人 | `-O3 -ffast-math` | 8.669 | 8.669 | 5.8% | 10.677 | 4 |
| 8 图，0 人 | `-Ofast` | 8.617 | 8.617 | 6.3% | 10.360 | 4 |
| 8 图，32 人 | `-O3` | 9.269 | 11.844 | 基线 | 15.614 | 4 |
| 8 图，32 人 | `-O3 -ffast-math` | 8.785 | 11.424 | 3.5% | 15.303 | 3 |
| 8 图，32 人 | `-Ofast` | 8.792 | 11.403 | 3.7% | 15.336 | 4 |
| Garden，64 人 | `-O3` | 9.406 | 17.745 | 基线 | 27.501 | 11 |
| Garden，64 人 | `-O3 -ffast-math` | 8.571 | 16.877 | 4.9% | 26.603 | 3 |
| Garden，64 人 | `-Ofast` | 8.525 | 16.846 | 5.1% | 26.617 | 8 |

仅看模拟段，快速数学构建观测下降约 5.1%–9.4%；加上投影、协议与客户端开销后
下降更小。全部玩家场景的 `aliveFraction=1`，没有重生，不是通过减少存活玩家来降负载。

标准 `-O3` 的 8 图 32 人场景总 P99 为 17.209 ms，三轮最大值为 33.736 ms；
Garden 64 人的总 P99 为 29.067 ms，最大值为 36.925 ms。当前平均耗时满足 30 ms，
但仍有少量超预算 tick，尤其单图拥挤场景需要继续关注投影峰值。

无玩家场景三轮 `-O3` 的全部 8 图摘要完全一致，实体数均由 24,208 增至 27,041。
两种快速数学构建的 8 图摘要均与 `-O3` 不同，实体数均由 24,208 增至 27,047；
两种快速数学构建彼此相同。这不仅是计时噪声。玩家身份由普通访客流程随机生成，
有玩家的跨进程场景不要求摘要相同；串行/并行一致性另由固定账号的原生测试验证。

## 30 ms 下的串行对照

另外以相同 `-O3` 二进制、种子、步长、预热和计时 tick 数补测
`--world-threads 1`，并行列采用上表的三轮中位数。这一补充对照的串行样本数
为无玩家一次、32 人两次，未混入编译选项三轮矩阵。

| 场景 | 串行模拟均值 ms | 串行总均值 ms | 串行总 P95 ms | 并行总均值 ms | 总耗时加速比 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 8 图，0 人 | 36.379 | 36.379 | 40.625 | 9.202 | 3.95 倍 |
| 8 图，32 人，首次 | 41.632 | 44.373 | 52.544 | 11.844 | 3.75 倍 |
| 8 图，32 人，复测 | 41.872 | 44.686 | 51.961 | 11.844 | 3.77 倍 |

无玩家串行有 995/1000 tick 超过 30 ms，两次 32 人串行均为 1000/1000。
无玩家串行与三次并行的 8 图最终摘要全部一致，实体数同为 24,208 → 27,041。
32 人串行的最终实体数均为 27,247，所有玩家存活、无重生。

首次 32 人串行保留了一次总墙钟 1129.726 ms 的异常 tick，其中模拟为
1072.049 ms、进程 CPU 为 121.312 ms。复测未再出现秒级停顿，总最大值为
204.591 ms，但平均值及 P95 与首次接近。未删除异常样本，也未把该异常单独
作为并行收益；此处不对暂停或调度干扰的具体来源作未经采样的归因。

## 正确性

| 检查 | `-O3` | `-O3 -ffast-math` | `-Ofast` |
| --- | --- | --- | --- |
| 原生 CTest | 33/33 通过 | 21/33 通过 | 21/33 通过 |
| NaN/Inf 协议值、无限角度、非有限量化值拒绝 | 通过 | 失败 | 失败 |
| 非有限坐标生成拒绝 | 通过 | 失败 | 失败 |
| 战斗、AI、录像行为、跨图会话契约 | 通过 | 多项失败 | 同样失败 |

两种快速数学选项失败的测试集合完全相同：`world_core`、`world_simulation`、
`world_store`、`world_bonus`、`world_world`、`world_combat`、`world_behavior`、
`world_magic_mimic`、`world_recording_combat`、`world_ocean_jungle_behavior`、
`world_sewers_behavior`、`world_route_session`。失败既包括非有限数值拒绝，也包括追逐、
攻击、召唤和移动行为，不只是浮点末位精度断言。

本机编译器对 `-Ofast` 给出弃用诊断，建议用 `-O3 -ffast-math` 获得相同行为。
保存的 `clang++ -###` 输出显示两者都启用了忽略 NaN/Inf、重排浮点运算、
倒数与快速 FMA 等选项；仓库中的非有限数值边界和 AI 中的 infinity 初始距离
与这些假设不兼容。此处不通过放宽现有回归断言来接纳实验选项。

30 ms/60 ms 的串行与并行逐 tick 摘要、回调顺序、动态地图和异常恢复检查通过；
更新后的 `world_parallel` 在 ThreadSanitizer 下通过，无竞态报告。
Node.js 单元测试 64/64 通过。正式 `build/world/native` 已重新构建，
启动冒烟确认 `stepMs=30`、`publishMs=60`、`worldThreads=4`，HTTP health 返回 200，
启动记录与 health 的规则 SHA-256 一致：

```text
f0babf996c0f4e35e58d2f15277c8ffea92d5ade69eea6cf28e144fbb6aa9700
```

## 复现与原始结果

标准构建：

```sh
cmake -S . -B build/performance -DCMAKE_BUILD_TYPE=Release \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O3 -g -DNDEBUG' -DWORLD_BUILD_BENCHMARKS=ON
cmake --build build/performance --parallel 4
ctest --test-dir build/performance --output-on-failure -j 4
```

另建 `build/performance-fastmath`、`build/performance-ofast`，分别将
`CMAKE_CXX_FLAGS_RELEASE` 设置为 `-O3 -ffast-math -g -DNDEBUG`、
`-Ofast -g -DNDEBUG`，完整构建并运行相同的 CTest。可通过
`FETCHCONTENT_SOURCE_DIR_WORLD_BOOST` 指向已经下载且验证过的 Boost 源码，
避免多份下载或不同生成器共享 FetchContent 的 subbuild 缓存。

每个二进制依次执行下列三个场景，重复三轮；轮换执行顺序为
`O3 → fastmath → Ofast`、`fastmath → Ofast → O3`、`Ofast → O3 → fastmath`：

```sh
build/performance/world_benchmark --map garden --all-worlds --players 0 \
  --seed 1 --world-threads 0 --warmup 200 --ticks 1000
build/performance/world_benchmark --map garden --all-worlds --players 32 \
  --seed 1 --world-threads 0 --warmup 200 --ticks 1000
build/performance/world_benchmark --map garden --players 64 \
  --seed 1 --world-threads 0 --warmup 200 --ticks 1000
```

串行补测使用前两条命令，将 `--world-threads 0` 改为 `--world-threads 1`。

本机完整原始结果位于 `reports/local/world-30ms-compiler-performance-2026-12-10/`：
每轮 `.jsonl` 和 `.stderr.txt`、`runs.json`、`comparison.json`、
`serial-comparison.json`、`manifest.json`、编译器选项展开、构建日志、各组 CTest 日志、
`node-unit.log`、`ctest-tsan.log` 和 `host-smoke.json`。
本地目录受 `.gitignore` 管理，本报告保留可审查的配置、结论及汇总数据。
