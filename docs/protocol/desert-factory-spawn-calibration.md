# Desert / Factory 刷怪比例校准（2026-12-17）

可复核统计保存在
[desert-factory-spawn-calibration.json](evidence/desert-factory-spawn-calibration.json)。
本报告只校准**物种权重**；稀有度仍使用原来的难度高斯曲线，区域密度、容量和重刷间隔不变。

## 口径

- 使用现有冻结 reader，不新增传输或鉴权解码。Desert 的 5 条物理 socket 按
  `(epoch, tick, sequence)` 合并；Factory 使用 `factory_wire.py` 的 sanitized entity rows。
- 以不同的 `(epoch, handle)` 的**第一条已校验 mob full**作为一次首见。优先最小 tick，
  同 tick 再按最小 sequence 去重；不使用收包时间或视频帧。
- 只统计首次位置落在普通池多边形内的野生独立头部。Desert 的 `density > 0` 并同时位于
  多个正密度多边形时，只有这些多边形的 `mobs` 字符串都恰好为 `desert` 才算普通池样本。
  Factory 的 8 个普通房间改为引用同一个命名的 `factory` 池，因此把这 8 个房间一起拟合。
- 分节身体不占独立生成槽，也不算一次物种抽取。Desert 的 owned `fire_ant_soldier`
  通过 `petalOwner` 指向 Fire Ant Burrow，全部排除；本录像 wild 实体的未拥有
  `petalOwner` 值为 `32799`。Factory 的 `assembler` 不是普通 encounter，另行排除。
- 每个样本首见的完整位置、tick、sequence、handle 在 evidence JSON 的
  `firstSightWitnesses` 中。权重默认直接使用首见计数，与已有的 Garden/Jungle 校准同一
  做法；唯一人工保留项是 `ladybug_shiny` 的池权重 2（普通池首见为 0）。
- 这仍是**首见 encounter 比例**，不是官方生成 roll 的直接反编译。移动路线、战斗、
  可见范围和玩家停留时间都会影响样本；计数相近的物种差异不应解读成显著性检验。

## Desert

样本范围：24 个合格的纯 `desert` 多边形里访问到 7 个，共 1,268 个野生独立首见；
加入 `ladybug_shiny` 的人工保留权重 2 后，应用权重合计 1,270。
首见落点被显式加权区覆盖而被排除的野生样本 351 个，另 34 个在正密度刷怪多边形外；
570 个 Desert 蜈蚣身体和 1,008 个各 Burrow 释放的 Soldier 没有被算进权重分母。

| Desert sid | 录像首见数 | 池内比例 | 原占位权重 |
| --- | ---: | ---: | ---: |
| scorpion | 483 | 38.03% | 1 |
| beetle | 457 | 35.98% | 1 |
| sandstorm | 153 | 12.05% | 1 |
| cactus | 61 | 4.80% | 1 |
| centipede_desert | 42 | 3.31% | 0.25 |
| fire_ant_burrow | 40 | 3.15% | 0.25 |
| fire_ant_soldier | 31 | 2.44% | 1 |
| ladybug_shiny | 2（人工保留） | 0.16% | 1 |
| beetle_nazar | 1 | 0.08% | 未入池 |
| 合计 | 1,270 | 100% | — |

原池的 `fire_ant_baby`、`fire_ant_worker` 在本次普通池首见中不可见，移出 `desert`
普通池；`ladybug_shiny` 在普通池样本中没有首见，但按要求保留在池中并设权重 2
（地图自带的 `ladybug_shiny:0.025` 显式区也仍保留）。录像里
`beetle_nazar` 两个首见中一个位于纯普通池、一个位于显式加权区，因此加入普通池的最小
非零权重 1。除 `ladybug_shiny` 外按整数计数直接写入 `parse_mob_weights` 的 `desert` 池；池仍只贡献
TMJ 的 1 份额，区域自身的 `cactus:0.25`、`fire_ant_burrow:0.01` 等额外项不与池内权重
合并重新归一化。这样原来显式加权区仍保留各自的区域浓度。

说明：Burrow 的 40 是 Burrow 头自身的首见数，不是释放的 1,008 只 soldiers；普通池
自然生成的 `fire_ant_soldier` 只有 31，故其权重从占位 1 降为 31/1270。Desert Centipede
用头计数，`centipede_desert_body` 不计入权重分母。

## Factory

7 个访问到的普通 Factory 房间（全部 8 个普通房间引用同一个 `factory` 池），共 1,570 个
普通 mob 首见。`assembler` 的 8 个首见和 78 个落在普通房间外的 Factory group 首见
（wasp 33、spider 24、crab 14、flower 7）不参与权重；房间外样本包括 Garden 入口的
mecha 刷新。Garden 入口和 `br/factory` 的显式列表不在这次校准范围内，继续保留原权重。

| Factory sid | 录像首见数 | 拟合比例 | 原 TMJ 权重 |
| --- | ---: | ---: | ---: |
| wasp_mecha | 613 | 39.04% | 4 |
| spider_mecha | 516 | 32.87% | 4 |
| crab_mecha | 298 | 18.98% | 2 |
| mecha_flower | 108 | 6.88% | 1 |
| barrel | 35 | 2.23% | 0.2 |
| 合计 | 1,570 | 100% | 11.2 |

与录像相比，原 TMJ 中 Wasp 与 Spider 的 4:4 相等被轻微打破（Wasp 约 39%，Spider
约 33%），Mecha Flower 被高估（约 9% 对 6.9%），Barrel 的稀有度略升（约 1.8% 到
2.2%），Crab 接近（约 17.9% 到 19.0%）。因此在 `pools` 中新增 `factory` 池，权重
取上面的整数计数；8 个普通 Factory 房间的 `mobs` 字段由旧显式串改为 `factory`，解析
时和 `garden` / `desert` 等池一样按总权重 1,570 归一化。Factory 的 `assembler:1`
区不受影响，其他地图的显式权重保持原样。

`tools/maps/compile_world.py` 仅将 `factory` 地图中的这条原始完整权重串转换为命名池，
保证重新生成地图时保留校准；原始 properties / raw 仍完整保留。

## 实现与验证

| 文件 | 改动 |
| --- | --- |
| `server/world/garden_map.cpp` | `desert` 池使用上述计数（新增 nazar，`ladybug_shiny` 为 2，删除未见的 ant 占位项）；`pools` 新增 `factory` 池（上述五个权重），无 `map_id` 分支 |
| `data/maps/world/factory.compiled.json` 等三份地图索引 | 8 个普通 Factory 房间的 `mobs` 改为引用 `factory` 池；同步 `index.json` / `report.json` 的文件 SHA-256 与字节数 |
| `tools/recording/audit/desert_factory_spawn.py` | 从已合并的 Desert track cache 和 Factory sanitized entity cache 统计首见及权重，写出 evidence JSON |
| `docs/protocol/evidence/desert-factory-spawn-calibration.json` | 输入 SHA-256、各地区/各物种计数、首见见证和权重 |
| `tests/native/ecology_test.cpp` | 回归期望覆盖新的 Desert 池、Factory 房间权重，并确认 Garden 入口和其他池不被改写 |

复现（临时缓存只用于提速，不是证据来源）：

```sh
python3 tools/recording/audit/desert_mob.py \
  --track-cache /tmp/desert-tracks.pickle --output /tmp/desert-mob-audit.json
python3 -m tools.protocol.recognize \
  data/local/protocol-recognizer/cf6185d2/client.wasm --output /tmp/factory-spec.json
python3 -m tools.recording.audit.factory_wire data/local/recording/Factory \
  --spec /tmp/factory-spec.json --prefix /tmp/factory-v4
python3 tools/recording/audit/factory_mob.py \
  --entities /tmp/factory-v4-entities.ndjson \
  --cache /tmp/factory-mob-v4.pickle --output /tmp/factory-mob-audit.json
python3 tools/recording/audit/desert_factory_spawn.py \
  --desert-cache /tmp/desert-tracks.pickle \
  --factory-cache /tmp/factory-mob-v4.pickle
```

`world_ecology_test` 的 Desert 固定种子采样从原来的少数蜈蚣头变为 4,480 个头中的
143 条头（约 3.19%），仍保持稀有且非零。完整原生 CTest **47/47** 通过。
