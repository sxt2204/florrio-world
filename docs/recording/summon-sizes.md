# 全录像召唤物尺寸校准

2026-12-11。检查全部 **30** 份录像、**71,873** 个已解码世界快照，复用
[召唤物碰撞审计](summon-contacts.md)的有界实体解析及脱敏缓存。
工具为 [`summon_sizes.py`](../../tools/recording/audit/summon_sizes.py)，
逐录像结果、events SHA-256、尺寸及描述符的独立来源位置见
[`summon-sizes.json`](evidence/summon-sizes.json)。

测量对象是原服务器下发的 **radius，非直径或截图像素**。实体数量在每份录像内按
`(shard, epoch, handle)` 去重，跨 socket 不重复计数；不同录像仍可能拍到同一实体，
不能把总数解释为独立随机实验次数。完整记录重置状态，稀疏半径、类型、友方标记和
来源链接分别更新，尺寸见证保留实际携带该字段的包序号和偏移。

## 玩家召唤物

兵蚁、甲虫和沙暴统一采用：

```text
M = 普通野生实体的稀有度尺寸倍率
召唤物半径 = Common 基础半径 × float32(cbrt(M))
M(Common..Super) = [1, 1.2, 1.5, 1.9, 3, 5, 8, 13]
```

固定尺寸最终下发时再转换为 float32。中间倍率的 float32 舍入有实测意义：
直接用 double 立方根、最后才舍入，会让 Epic 兵蚁和甲虫的半径相差一个 ULP。
原实现按普通野生半径乘兵蚁/甲虫 `0.25`、沙暴 `0.48`，无法跨稀有度成立。

Common 基础半径有独立野生对照：兵蚁20；Desert 野生甲虫从 Common40、
Unusual48、Rare60、Epic76、Legendary120、Mythic200 到 Ultra320。
Desert 的38个 Common 野生沙暴记录为 `50.011890..74.971436`，继续使用已有
`[50,75]` 随机基础半径近似；玩家召唤缩放作用于同一次抽样，出生避让不重新抽样。

| 玩家召唤物 | 稀有度 | 录像内实体记录数 | 实测半径 | 旧公式半径或范围 |
| --- | --- | ---: | --- | --- |
| Soldier Ant | Rare | 14 | 22.894285202026367 | 7.5 |
| Soldier Ant | Epic | 13 | 24.77124786376953 | 9.5 |
| Soldier Ant | Mythic | 24 | 34.199520111083984 | 25 |
| Soldier Ant | Ultra | 12 | 40 | 40 |
| Beetle | Epic | 1 | 49.54249572753906 | 19 |
| Beetle | Mythic | 5 | 68.39904022216797 | 50 |
| Beetle | Ultra | 6 | 80 | 80 |
| Sandstorm | Epic | 10 | 63.129665..91.941452 | 45.6..68.4 |
| Sandstorm | Legendary | 199 | 72.319519..107.747169 | 72..108 |
| Sandstorm | Mythic | 7 | 90.363861..127.328888 | 120..180 |
| Square | Common | 4 | 30 | 30 |

只用 Rare/Epic 兵蚁拟合 `radius / commonRadius = M^p`，每个物种/稀有度/尺寸
只贡献一次，得到 `p=0.3333334013`。保留 Mythic/Ultra 兵蚁及全部甲虫作为交叉验证，
使用立方根和 float32 中间倍率后，**75 个固定尺寸记录全部逐位匹配**。
未通过重复计入同一实体或多份录像来提高拟合权重。

沙暴按相同倍率归一化后的 Common 半径范围分别为：

| 稀有度 | 归一化实测范围 | 新公式半径范围 |
| --- | --- | --- |
| Epic | 50.970115..74.232397 | 61.928116..92.892174 |
| Legendary | 50.143555..74.707716 | 72.112480..108.168716 |
| Mythic | 52.845106..74.462385 | 85.498795..128.248199 |

216 个记录全部落入新公式范围。旧公式使 Epic 的7/10、Mythic 的6/7个记录落在
范围外；Legendary 的199个记录单独无法区分两条接近的曲线，不将其冒充独立证明。
没有观察到这些玩家召唤物在同一实体生命周期内修改 wire 半径。

Square 保留普通野生尺寸倍率。其 Common30 与录像一致，英文
[Mysterious Stick](../../reference/wiki/en/petals/Mysterious_Stick.md#trivia)
明确将 Square 排除在召唤物缩小规则之外。更高稀有度 Square 未录到，不宣称已验证。

## 野生子代与其他来源链接

已识别来源的 **136 个逐录像/子类/稀有度/父类分组**，以及5组
`Silverfish -> Fly` 原生关联，都符合现有普通野生尺寸倍率；不应用玩家召唤物的立方根。
以下是用于核对的 Common 基础半径及关系，具体稀有度和包位置均保留在 JSON：

| 来源关系 | 子实体 Common 基础半径 |
| --- | --- |
| Ant Hole -> Baby/Worker/Soldier/Queen Ant | 17.5 / 20 / 20 / 40 |
| Queen Ant -> Ant Egg / Soldier Ant；Ant Egg -> Soldier Ant | 30 / 20；20 |
| Fire Ant Burrow -> Soldier Fire Ant | 20 |
| Termite Mound -> Baby/Worker/Soldier Termite / Overmind | 17.5 / 20 / 20 / 90 |
| Super Wasp -> Ultra Wasp | 30，Ultra 实测240 |
| Garbage -> Fly；Silverfish 关联 Fly | 14 |

例如 Epic 蚁后来源的兵蚁为38、蚁蛋为57，孵化后的野生兵蚁仍为38；
同稀有度玩家兵蚁则为24.771248。Fly 的 Unusual wire 半径为16.800001，
完整倍率拟合允许普通 float32 运算的微小舍入差。

世界管理器32795/32806链接不作为召唤来源；必须独立识别到父实体为 mob。
Silverfish -> Fly 只证明关联，不据此推断直接生育。蜈蚣/Leech 分节、Silverfish
搬运的 Garbage 另列尺寸清单，不套用召唤公式，也不使用身体段自身的默认目录值拟合
继承头部尺寸的实体。

wire 半径不必等于每个物种的绘图外接圆。例如已有
[Sewers 审计](sewers-overlap.md)确认原客户端 Fly 绘制按描述符稀有度使用固定尺寸。
本次没有用 Fly 画面大小反推碰撞半径，也没有向原客户端添加绘制逻辑。

## 实现、限制与复现

[`rarity_radius.hpp`](../../server/world/rarity_radius.hpp)的召唤缩放改为依赖稀有度，
Egg 破壳与 Stick/Magic Stick 定时生成两条路径均采用它；普通野生生成、野生子代、
Square 保留已有完整倍率。生成时只采样一次，碰撞半径、出生净空与原生协议显示半径
共用该值。甲虫 Common40 的生成器注释改用 Desert 野生对照，不再循环依赖旧缩放假设。

这是**录像拟合**，不是已恢复的原服务端公式。固定召唤物实测只覆盖 Rare/Epic/
Mythic/Ultra，沙暴只覆盖 Epic/Legendary/Mythic，Square 只覆盖 Common。
其他稀有度属于公式外推；Eternal/Unique 的野生尺寸倍率仍是既有本地回退值。
随机尺寸的精确端点与均匀分布也未被独立恢复。

“全录像检查”指已访问每份录像，不表示每个网络包或实体布局都成功解码；
缺失 hello、codec 状态和未知布局的限制见
[碰撞审计](summon-contacts.md#覆盖限制与复现)及其逐录像 diagnostics。
本次 JSON 不包含名字、聊天、鉴权、原始包体或 socket URL 路径。

已有经过校验的缓存时运行：

```sh
python3 tools/recording/audit/summon_sizes.py
python3 -m unittest tests.recording.summon_sizes_test tests.recording.summon_contacts_test tests.recording.ant_hell_radii_test
cmake --build build/world/native -j 8
ctest --test-dir build/world/native --output-on-failure -j 8
```

缓存不存在时，先按[碰撞审计的复现步骤](summon-contacts.md#覆盖限制与复现)提取。
工具验证缓存 schema 和原 events SHA-256 后重放全量记录。

原生回归走真实 Egg 破壳及沙暴定时生成路径，检查多稀有度的碰撞/显示半径、随机半径
不被重复抽样、同物种野生半径不被缩小。录像回归覆盖稀疏半径变化、full 状态重置、
跨 socket/epoch/shard 去重和父链接分类，以及全量实测尺寸。
验证结果：完整原生构建成功，CTest **35/35**、相关录像测试 **10/10** 通过，
`git diff --check` 通过。
