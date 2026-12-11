# World 服务端性能实测：2026-12-10

后续代码修复及 60/60 ms 配置的对照结果见 [性能修复记录](world-performance-fixes-2026-12-10.md)。

当前源码基线 `4e8a8f37496088b3bc6d9960a69bd9b0ae174235`。本次新增独立基准和采样汇总工具，
未修改正式模拟、会话、协议或客户端代码。

实测发现三个直接影响 30 ms tick 预算的问题：

1. Sewers 每约 10 秒发生一次批量召唤尖峰，三种随机种子均复现；补充复测单 tick 达
   **213.966 ms**，其中进程 CPU 耗时 **212.724 ms**。
2. Garden 出生区聚集 64 名玩家时，投影平均 **37.442 ms**，整 tick 平均
   **49.378 ms**；1000 个 tick 全部超出预算。公会标签重复查询是投影中的主要可消除开销。
3. 八张地图全部激活后，即使零玩家，整 tick 平均也达 **34.074 ms**，
   **570/600** 个 tick 超过 30 ms。所有已激活实例在同一线程上持续推进。

## 环境与方法

- Apple M2 Pro，10 核，16 GiB 内存，macOS 26.7.3，arm64。
- AppleClang 21.0.0；独立 `build/performance`，`Release`，`-O3 -g -DNDEBUG`。
- 当前 `52618cae` 客户端包、启用的八张编译地图、正式内容目录及 `2026.12.06-desert` 规则。
- 模拟步长与发布周期均为 30 ms。无采样计时场景先独立执行首次生态填充，再预热 200 tick；
  单地图测量 1000 tick，八图联合场景测量 600 tick。
- 八图逐张空载使用种子 1、2、3 各一轮；其余无采样计时使用种子 1。
  主表总计 **31,200 个计时 tick**，另有 Sewers 尖峰补测 1000 tick；
  合计 **32,200 tick**，不含预热、短测和采样器附加的运行。
- 多人场景使用普通访客初始配装，在出生区聚集并攻击；逐 tick 发送可靠输入并确认投影。
  默认场景存活率为 100%，没有通过死亡或投影背压降低负载。
- 使用独立内存 SQLite，接入正式拾取、击杀、检查点等处理器。
  数据库磁盘提交、HTTP/WebSocket 传输及客户端渲染不在计时范围。
- 每场景串行执行。计时运行与调用栈采样分开；本机原有服务和日常应用仍在运行，
  数字用于本机定位与对比，不作为独占生产服务器容量结论。

`simulation` 计时正式模拟，`projection` 计时所有玩家的 `Session::tick`，
`receive` 计时服务端处理输入与确认。`total` 另含基准客户端编解码与管理开销，
所以不等于前三者之和。地图加载和导航准备不计入 `firstStepMs` 或常规 tick。

## 地图空载

单位 ms；平均值是三轮平均耗时的算术平均，P95 列为各轮 P95 的范围，
最大值取三轮最坏值，未将不同轮次的百分位数混合计算。

| 地图 | 平均 | P95 范围 | 最大值 | 超过 30 ms |
| --- | --- | --- | --- | --- |
| ant_hell | 3.937 | 4.374–4.643 | 7.840 | 0/3000 |
| desert | 6.514 | 7.325–8.410 | 24.033 | 0/3000 |
| factory | 2.228 | 2.432–2.580 | 6.971 | 0/3000 |
| garden | 4.600 | 5.511–6.022 | 13.967 | 0/3000 |
| jungle | 4.014 | 4.383–4.582 | 11.606 | 0/3000 |
| ocean | 4.486 | 4.980–5.261 | 6.535 | 0/3000 |
| sewers | 4.527 | 5.861–6.116 | 208.662 | 9/3000 |
| training_grounds | 0.415 | 0.443–0.496 | 0.652 | 0/3000 |

Desert 的常规平均耗时最高。Sewers 的平均值掩盖了周期性尖峰；
种子 1、2、3 各有 3 个 tick 超时，最大值分别为 208.662、182.602、204.193 ms。

## 玩家与联合负载

单位 ms，表中模拟、投影、总计均为平均值。玩家位于 Garden；联合场景额外激活其余七图。

| 场景 | 模拟 | 投影 | 总计 | 总计 P95 | 总计 P99 | 超过 30 ms |
| --- | --- | --- | --- | --- | --- | --- |
| Garden，0 人 | 4.771 | 0.000 | 4.771 | 5.948 | 6.453 | 0/1000 |
| Garden，1 人 | 5.856 | 0.345 | 6.205 | 7.419 | 7.937 | 0/1000 |
| Garden，8 人 | 5.975 | 1.285 | 7.283 | 8.421 | 8.983 | 0/1000 |
| Garden，32 人 | 7.640 | 9.921 | 17.724 | 19.600 | 20.558 | 0/1000 |
| Garden，64 人 | 11.391 | 37.442 | 49.378 | 51.148 | 52.533 | 1000/1000 |
| Garden，32 人移动 | 7.645 | 11.012 | 18.859 | 20.588 | 22.319 | 3/1000 |
| 八图，0 人 | 34.074 | 0.000 | 34.074 | 37.372 | 38.414 | 570/600 |
| 八图，32 人 | 37.217 | 9.973 | 47.352 | 50.080 | 54.367 | 600/600 |

64 人场景中，投影占整 tick 平均耗时约 76%；`receive` 仅 0.332 ms。
32 人移动场景存活率 99.9844%，发生 5 次普通重生，最慢 tick 为 51.072 ms。
这是所有人聚集在同一视野内的压力负载，不能直接外推为分散玩家的容量上限。

八图空载实体数由 24,208 增至 26,189；八图 32 人由 24,403 增至 26,405。
Sewers 自主召唤使实体数随运行时间增长，不能只用刚启动时的生态规模评价负载。

## 已定位路径

### 1. Sewers 同步召唤与全量子代统计

路径：

```text
WorldInstance::step
  update_mobs
    update_mob_attack
      mob_summon
        遍历 mob_brains_
          profile(child_id) -> profiles_.find
```

源码位置：`server/world/mob_ai.cpp:391`、`:394`、`:395`，
以及 `server/world/world_instance.cpp:1963`。

补充无采样复测 `sewers-spikes.jsonl`：

| 世界 tick | 墙钟 ms | CPU ms | 实体数 | 当 tick 召唤事件 |
| --- | --- | --- | --- | --- |
| 336 | 126.680 | 126.566 | 3043 | 737 |
| 670 | 183.032 | 182.814 | 3854 | 737 |
| 1004 | 213.966 | 212.724 | 4651 | 737 |

大量 Garbage 同时到达十秒召唤周期。每个 Garbage 都遍历全部 `mob_brains_`，
先调用 `profile()` 查找，再判断子代类型与 summoner；即使达到召唤上限，该扫描仍先执行。
按代码结构，G 个同时到期的 Garbage、M 个怪物会产生 O(G × M) 次 profile 查找，
查找本身使用 `std::map`。

独立 10 秒 Sewers 调用栈中，`mob_summon` 子树有 842 个样本，
其中 **647 个，76.84%** 落在 `profile()`；符号化栈直接指向 `mob_ai.cpp:394–397`。
这与慢 tick 的同步事件和 CPU 耗时相互印证。

建议优先维护按 summoner 索引的存活子代集合或计数，随生成、死亡、清理更新；
保留当前召唤时序与数量规则。

### 2. 每个观察者重复查询可见玩家的公会

```text
Session::tick
  Sessions::project_guild_tags
    对每个可见 player 调用 Guests::guild
      member_guild + read_guild
        Statement -> sqlite3_prepare_v2
```

源码位置：`server/app/session.cpp:2542`，`server/app/social.cpp:600`、`:609`，
`server/store/guests.cpp:1809`、`:1814`、`:1906`、`:33`。

Garden 64 人的独立 10 秒采样，以 `Session::tick` 为根，共 5842 个样本：

| 子路径 | inclusive 样本 | 占 Session::tick |
| --- | --- | --- |
| world_delta_records | 3302 | 56.52% |
| project_guild_tags | 2231 | 38.19% |
| Guests::guild | 2158 | 36.94% |
| sqlite3LockAndPrepare | 1710 | 29.27% |
| world_interest_entities | 1515 | 25.93% |
| position_delta | 1159 | 19.84% |

这些是包含子调用的占比，不能相加。全部测试账号都没有公会，
但 `Guests::guild` 仍执行成员查询和空公会查询，并在每次调用中准备 SQL。
从双重遍历可推导：N 个互相可见的玩家，每 tick 产生约 N² 次公会读取；
64 人对应约 4096 次读取，尚未计入其他社交查询。

建议按账号缓存标签及“无公会”结果，在公会变更时失效；
同一 tick 的观察者共享查询结果，并复用 prepared statement。

### 3. 视野快照与增量记录重复构造

```text
Session::tick_world
  world_delta_records
    world_interest_entities
      entities_in_interest -> view / flower_appearance
    position_delta -> SparseEntity::finish
```

源码位置：`server/app/session.cpp:538`、`:597`、`:714`，
`server/world/world_instance.cpp:1755`、`:1902`。

64 人投影采样中，视野实体构造占 25.93%，坐标增量构造占 19.84%。
玩家从 32 增至 64 时，投影平均耗时由 9.921 增至 37.442 ms，
约为 3.77 倍；聚集场景下，相同实体状态为每个观察者重复读取和构造。
64 人、1000 tick 共生成约 459 MB 编码帧，此处只计编码，没有网络发送成本。

建议按 tick 共享实体只读视图、外观和天赋等派生结果，
继续为各会话保留独立句柄、确认基线和 AOI 过滤；
减少每条字段记录的临时 vector 分配。

### 4. 全部激活地图的持续模拟与碰撞

宿主 `server/net/host.cpp:163` 在同一事件循环中调用 `WorldRouter::step`，
后者在 `server/app/world_router.cpp:255` 顺序推进全部已激活实例。
地图按需激活，资源加载本身不会立即激活八图；激活后没有在零观察者时退出该循环。

八图空载已经超出预算，意味着模拟路径必须优化，单独优化投影无法解决该场景。
八图空载的独立 10 秒调用栈以 `WorldInstance::step` 为根，共 7618 个样本：

| 子路径 | inclusive 样本 | 占模拟样本 |
| --- | --- | --- |
| update_mobs | 2916 | 38.28% |
| resolve_contacts | 2560 | 33.60% |
| resolve_body_collisions | 2311 | 30.34% |
| GardenMap::resolve_movement | 2088 | 27.41% |
| swept_circle_hits | 1320 | 17.33% |
| update_knockback | 706 | 9.27% |

`resolve_body_collisions` 属于 `resolve_contacts`，几何扫掠也出现在多个上层路径中，
以上包含子调用的占比不能相加。具体开销位置：

- `server/world/garden_map.cpp:843` 起，碰墙后的每个接触最多执行 32 次二分扫掠，
  每段最多 4 次接触。
- `server/world/spatial_constraints.cpp:122` 遍历实体进行 reachable 校验，
  `:170` 重建实体索引，`:216` 再为每个身体查询并排序候选对。
- `server/world/combat.cpp:831` 的 Web 刷新等阶段还会重复遍历实体。

优化应优先减少重复几何校验、重复索引构建和全量遍历，同时保留连续生态、
碰撞顺序及现有录像校准行为。不能直接用停止无人地图的时间推进代替这些优化。

## 复现与证据

构建、参数及采样说明见 [tools/performance/README.md](../tools/performance/README.md)。
本机原始数据目录为 `reports/local/world-performance-2026-12-10/`：

- `maps-idle-seed{1,2,3}.jsonl`：24 个逐图空载场景。
- `garden-players{0,1,8,32,64}.jsonl`、`garden-moving32.jsonl`：玩家扩容与移动场景。
- `all-worlds-players{0,32}.jsonl`：八图联合运行。
- `sewers-spikes.jsonl`：附慢 tick CPU 与事件摘要的独立复测。
- `sewers.sample.txt`、`garden64.sample.txt`、`all-worlds.sample.txt`：当前构建的符号化调用栈；
  对应 `.summary.json` 为可重算的汇总，`*-profile.jsonl` 是附加采样器的运行，未用于上表计时。
- 初始探查另保留 `live-host.sample.txt` 与 `live-host.health.json`。
  该既有进程自报 revision `b90763d7020e` 且 dirty，与本次源码基线不同，
  只作运行现场参考，正式结论以新编译基准为准。

## 验证

独立 Release 基准及正式 `world_host` 均构建成功，新增 C++ 文件通过 `clang-format --dry-run --Werror`，
汇总脚本通过 Node 语法检查，三个当前构建采样文件均通过调用树计数一致性校验。

以下 CTest 五项全部通过：`world_world_session`、`world_world`、`world_ecology`、
`world_continuity`、`world_standalone_paths`。`git diff --check` 通过。
