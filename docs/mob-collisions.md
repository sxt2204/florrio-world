# 2026-12-07 Mob 碰撞箱归档与接入分析

已保存 ID 1–84 的全部原始 SVG，并从红色轮廓提取圆和胶囊组合。当前服务端以单圆统一处理接触；其中 33 项需要改用非圆形状。接入需要同时覆盖伤害、推挤、空间索引、出生及地图移动，单独调整 `simulation.radius` 无法表达这些形状。

本次交付为归档、提取工具、验证和接入方案，尚未修改运行时模拟。证据和比对截止于本次抓取；不将公共资源 URL 推定为某个客户端构建的组成部分。

## 1. 归档与证据

原站地址模板：`https://florr.io/mobs/collisions/{id}.svg`，`id=1..84`。

| 项目 | 结果 |
| --- | --- |
| 抓取时间 | 北京时间 2026-12-07 18:35:55–18:36:09（UTC 10:35:55–10:36:09） |
| 完整性 | 84/84，全部 HTTP 200、`image/svg+xml` |
| 原始 SVG 总量 | 1,998,932 字节 |
| 清单 SHA-256 | `054bcb6cbcc0a2f59075dea8aedf48603477d7d034b9c8f4cc643e60f68643f2` |
| SVG 适用构建 | 未确认；`manifest.json` 的 `buildBinding` 为 `null` |
| 本地比对目录 | 冻结自 `52618caec8c835bda88ce34c17aa6214ef3f7f84` 的 `data/catalog/catalog.json` |

入口：[图库](../reference/mob-collisions/2026-12-07/index.html)、[下载清单](../reference/mob-collisions/2026-12-07/manifest.json)、[完整几何](../reference/mob-collisions/2026-12-07/geometry.json)、[冻结目录上下文](../reference/mob-collisions/2026-12-07/catalog-context.json)。每个 SVG 的 SHA-256、原 URL、抓取时间、ETag 和 Last-Modified 均记录在清单中。Last-Modified 不证明发布日期或与本地 build 的绑定。

本地 `Mob` 目录有 83 项，下载有 84 项，这是身份分类差异：ID 57 Target Dummy 经地图对象路径表示，ID 84 Crystal 的目录角色为 object。不能按目录数组下标关联，也不能跳过 57 后将后续 ID 左移。提取参数按明确 ID 和 sid 对照，保留两者。

参考了已有原客户端静态证据 [rea-wasm-complete.json](../reference/8dc46ade/evidence/client-update/rea-wasm-complete.json)，Evidence ID 为 `ev_9e61abc7182e71057ab4125aef60b4af8b4e440b58018d2de0dcd49eadf2f526`，Wasm SHA-256 为 `0c93a1070998824cdc0247f48668a9e05fb21f9280c298257db16b94a0af77bd`。该证据对应旧 build `8dc46ade`；其中 WAT 是静态解码表示，不是新版原服运行时证据。既有 mob 绘制导出 `_Util_GenerateMobImage` 并未提供已恢复的碰撞形状 ABI；因此这里直接归档原站碰撞图，不声称已从客户端恢复完整服务端物理规则。

## 2. 几何结果

| 图示类别 | Mob/对象数 | 说明 |
| --- | ---: | --- |
| 中心单圆 | 51 | 图示的形状可继续使用单圆，绝对世界尺度仍需校准 |
| 单胶囊 | 11 | 两端圆心之间的线段加固定半径 |
| 组合 | 22 | 多个圆/胶囊的并集，不能取其凸包作为最终接触形状 |
| 总计 | 84 | 共 125 个图元：84 圆、41 胶囊 |

33 项非中心单圆的完整 ID：

```text
4,6,7,8,10,11,22,23,27,28,29,30,38,39,43,44,46,47,
51,52,54,55,56,61,65,71,73,74,77,78,79,80,82
```

单胶囊的 11 项：

| ID | sid | 形状要点 |
| --- | --- | --- |
| 10,55,77,78 | beetle, beetle_hel, beetle_mummy, beetle_pharaoh | 横向胶囊，形状参数相同 |
| 27 | bumble_bee | 横向胶囊，有自己的长宽参数 |
| 30,74 | crab, crab_mecha | 纵向胶囊；外包圆约等于旧参考圆仍不代表形状相同 |
| 52 | roach | 横向胶囊 |
| 54,65 | firefly, firefly_magic | 横向胶囊，参数相同 |
| 79 | tomb | 横向胶囊 |

组合的 22 项：

| ID | sid / 类别 | 图元 |
| --- | --- | --- |
| 6,7,23,38,46,47,82 | Worker/Soldier Ant、Fire Ant、Termite、Diver Ant | 2 圆 |
| 8,39 | ant_queen, fire_ant_queen | 3 圆 |
| 4 | bee | 1 圆 + 2 胶囊 |
| 11,56,71 | hornet, wasp, wasp_mecha | 1 圆 + 2 胶囊，参数不同于 Bee |
| 22 | scorpion | 1 圆 + 2 胶囊，含纵向胶囊 |
| 28 | shell | 1 偏心圆 + 2 斜向胶囊 |
| 29 | starfish | 5 条径向胶囊 |
| 43,73 | leafbug, leafbug_shiny | 2 圆 + 1 胶囊 |
| 44 | mantis | 2 圆 + 1 胶囊 |
| 51 | bush | 5 条径向胶囊 |
| 61 | wasp_hel | 4 胶囊，包含斜向部分 |
| 80 | silverfish | 1 偏心圆 + 1 胶囊 |

### 坐标与提取方式

全部 SVG 使用 `viewBox="0 0 300 300"`，以 `(150,150)` 为参考原点，横轴向右、纵轴向下。工具只提取 `stroke="#ff2020"` 的红色轮廓，不将相同轮廓的半透明填充重复计数。实际 overlay 使用的 `M L H V Q T Z` 均已解析，包括相对坐标、隐式重复参数和光滑二次曲线控制点。

圆从曲线的极值包围盒恢复圆心和半径；胶囊从两条相反方向的直边恢复端点和半径。每段曲线取 17 点，独立检查到中心线段的距离是否等于半径；当前最大采样残差为 **0.00457895 SVG 单位**，拒绝阈值为 0.02。该残差是采样结果，不是曲线全域误差证明。源路径存在约 0.001 单位的圆整及曲线近似，JSON 内的小数不应当作原服精确常量。

`svgPrimitives` 保留原图坐标；`sourceElementIndex` 可定位原始 XML 图元。蓝色虚线已被转成填充 path，工具从其内外径中点估计中心线半径，生成便利字段 `localPrimitives`。单圆且没有蓝线时，以红圆自身半径归一化。

**蓝线与协议 radius 的等值关系尚未证明。** `geometry.json` 已将其标为 `diagram-relative; wire-radius binding unverified`。不能把 300 像素画布宽度当 mob 直径，也不能给所有图统一除以 83.333；复杂形状在 SVG 中的缩放不同。图示只提供一个静态形状，不包含不同状态下的伸缩、旋转插值、质量或墙体规则。

### 代表性相对参数

以下仅用于说明结构，单位 `R` 是上述候选图示参考半径，数值已取近似。完整拟合结果以 JSON 为准。

| 形状 | 相对几何 | 关于原点的包围半径 |
| --- | --- | ---: |
| Worker/Soldier Ant 等 7 项 | 圆心 `(-0.4,0),(0.4,0)`，半径 `0.675,0.875` | 约 1.275R |
| Queen Ant / Queen Fire Ant | 圆心 x 为 `-0.625,0,0.625`，半径 `0.8375,0.7125,0.6125` | 约 1.4625R |
| Beetle 系 4 项 | 胶囊端点 `(-0.25,0),(0.25,0)`，半径 `0.8375` | 约 1.0875R |
| Bee | 中心圆半径 `0.9`，两胶囊端点 x 约 `±0.44,±0.68`，半径 `0.794,0.62` | 约 1.30R |
| Hornet / Wasp / Mecha Wasp | 同为 3 图元，不能沿用 Bee 参数 | 约 1.40836R |
| Starfish | 5 胶囊从原点沿五方向伸出，轴长约 `1.3`、半径 `0.375` | 约 1.675R |
| Bush | 5 径向胶囊，轴长约 `0.75`、半径 `0.43333` | 约 1.18334R |
| Crab / Mecha Crab | 端点 `(0,-0.2),(0,0.2)`，半径 `0.8` | 约 1R |
| Silverfish | 胶囊端点 x 约 `-0.1,0.37`、半径 `0.83`；圆心 x 约 `-0.61667`、半径 `0.6` | 约 1.21666R |

Starfish 的外包圆会填平腕间空隙；Crab 的外包半径几乎不变，但侧向距离已经改变。这两例说明用单个增大或缩小的圆代替新形状会产生不同接触结果。

## 3. 当前服务端的接入位置

以下路径来自当前本地源码，描述现有实现，不代表原服规则。

| 环节 | 当前实现位置 | 需要的调整 |
| --- | --- | --- |
| 目录定义 | [world_catalog.hpp](../server/world/world_catalog.hpp)，`MobDefinition`；[world_catalog.cpp](../server/world/world_catalog.cpp) 的目录加载 | 当前只有 `simulation_radius/min/max`；新增明确的形状引用及冻结数据来源 |
| 半径生成 | [generate.py](../tools/catalog/generate.py)，本地 simulation 参数 | 在生成输入或独立形状包接入，避免只手改生成的 catalog |
| 实体状态 | [world_instance.hpp](../server/world/world_instance.hpp)，`EntityProfile` | 已有 radius、display_radius、previous_position；新增形状实例及旋转历史 |
| 出生尺度 | [world_instance.cpp](../server/world/world_instance.cpp)，`spawn_entity`、`sample_mob_radius`、`spawn_mob_with_radius` | 当前碰撞与显示半径初始相同；保留一次采样和稀有度/召唤倍率，整体缩放形状 |
| 空间索引 | 同文件 `rebuild_index`；[mob_ai.cpp](../server/world/mob_ai.cpp) 中的位置更新 | 当前使用 `aabb_around(position,radius)`；改为形状的世界 AABB 和运动包围 |
| 伤害接触 | [combat_math.hpp](../server/world/combat_math.hpp)，`swept_overlap`；[combat.cpp](../server/world/combat.cpp)，`resolve_contacts` | 当前为半径之和的平移扫掠圆；替换形状检测、扩大查询范围并修正投射物首撞排序 |
| 实体推挤 | [spatial_constraints.cpp](../server/world/spatial_constraints.cpp)，`resolve_body_collisions` | 当前按圆心连线及半径和计算穿透、用 radius² 加权；新增组合接触处理 |
| 出生和空位 | 同文件 `prepare_mob_placement`、`position_available`、`free_near` | 当前全部接受单圆；使用同一套实体形状和地图检测 |
| 墙体与移动 | [garden_map.hpp](../server/world/garden_map.hpp) 的 blocked、reachable、resolve_move 系列 | 现为多边形地图上的圆；增加胶囊/组合形状版本及转向扫掠 |
| 反冲与 AI | `world_instance.cpp::update_knockback`；`mob_ai.cpp::update_mobs` 等 | 平移、冲刺、反冲及朝向变化统一使用形状，更新索引 |
| 范围技能 | [petal_abilities.cpp](../server/world/petal_abilities.cpp) | 吸引、辐射等玩法范围与接触半径分别处理，不能全局机械替换 radius |
| 协议投影 | [session.cpp](../server/app/session.cpp)，`wire_angle`、`world_entity_records`；`WorldInstance::view` | 当前发送 display_radius，并使用 mob facing；沿用原客户端 type/radius/angle 的原生显示路径 |

当前伤害 broad phase 的查询包围还依赖固定 `mob_radius` 和速度预算；只更新索引中的 AABB 仍可能漏掉偏心圆、长胶囊端部。查询区域必须包含实际目标形状尺度及本 tick 的运动预算。

实体分离会先冻结候选对、按 slot 排序、每对处理一次，并在圆重叠准入时采用 binary32 运算。几何替换需要明确数值约定并更新回放基线，保留稳定配对顺序和既有阵营/关系过滤。尤其不能让 Ant Hole 参与原本豁免的分离，也不能破坏 Fire Ant Burrow、地下 Worm、附件、母子 Egg/Fly 等路径的现有规则。

## 4. 建议的实现方式

### 4.1 形状数据独立于显示尺度

建议新增冻结的 `data/collisions/` 数据包和 `server/world/collision_geometry.*`，前者从本归档生成，按 ID/sid 双重校验，包含源 SVG hash、单位说明及验证状态。服务端启动时一次加载，运行时不解析 SVG。

圆和胶囊统一表示为中心线端点 `a,b` 及半径 `r`，圆使用 `a == b`；每种 mob 的形状为这些图元的并集。当前最多 5 图元，存定长数组或小向量即可，仍以一个逻辑实体处理。

保留基础/显示半径的原语义，另存形状引用和边界。待证据确认后，用实体已经采样得到的尺度 `R` 构造世界形状：

```text
a_world = position + R * rotate(a_local, facing)
b_world = position + R * rotate(b_local, facing)
r_world = R * r_local
```

需先验证 SVG 朝向与现有 facing 是否同向、是否存在固定角偏移或轴反射。不要因 SVG 的纵轴向下就未经核对直接反转 y。当前 Body 已有 facing，但 EntityProfile 只有 previous_position；转动的连续检测还需要 previous_facing，并规定跨 ±π 的插值。

半径随机采样、[rarity_radius.hpp](../server/world/rarity_radius.hpp) 的既有稀有度倍率以及召唤缩放应整体作用于所有子形状，不能每个图元重新采样，也不能增加 RNG 消耗而改变世界随机序列。SVG 没有给出质量/惯性，不能自行按新形状面积重算；可先保留当前质量标度并将其列为待验证行为。

### 4.2 统一接触、包围与连续检测

静态窄相可统一为：计算两个中心线段的最短距离，与两图元半径之和比较，涵盖点–点、点–段、段–段。实现须处理线段交叉、平行、共线、退化以及法向无法由零距离直接确定的情况。图元并集的实体接触是“存在一对子形状接触”。

世界 AABB 对每条旋转后的中心线取端点 min/max，再扩张该图元半径，最后求并集。关于实体原点的保守包围半径为 `max(max(length(a),length(b)) + r)`；JSON 的 `conservativeRadiusRatio` 即候选相对值。粗筛可用这个半径，最终判定仍用真实图元。

本 tick 的 swept AABB 需要覆盖平移和旋转。只合并首尾姿态的 AABB 会漏过中间旋转到达的区域；可以先用实体中心运动段加保守半径构造运动包围，再做形状窄相。还需保留显示范围所需的边界，避免缩小碰撞 AABB 后影响可见性查询。

现有 `swept_overlap` 对相对平移的圆成立。替换时不能只测首尾姿态，否则高速花瓣、冲刺或原地转向都会漏撞。固定朝向的平移可以做对应的连续查询；存在旋转时采用有速度上界的保守推进或有误差界的细分，覆盖中间姿态。将旋转胶囊两个端点直接线性插值也不能准确覆盖圆弧轨迹。

投射物应按真实最早接触时刻 TOI 排序，不能继续按目标中心到运动线段的投影排序。多个图元命中同一个 mob 时，只对逻辑实体执行一次该 tick/冷却周期的接触、伤害、状态和销毁规则；穿透弹再按实体维度推进，避免一只五图元 Starfish 触发五次伤害。

### 4.3 推挤与地图

多个子形状可能同时重叠，不能对每对子形状重复施加一份完整的圆碰撞冲量。建议每个已排序实体对收集、约简接触，使用有限次确定性迭代处理穿透，移动后重新检测残余接触。单取最深穿透作为一次平移并不保证组合形状已经分离；直接按实体中心连线也会给出错误法向。

地图碰撞应对真实多边形边界复用胶囊/线段距离，同时检查地图内外及障碍包含关系；只测边界距离不足以判定整个图元处在可通行区域。出生、AI 平移、冲刺、反冲以及只转向不平移的情况都需要统一入口。组合形状的每个图元均须满足地图约束。

如分阶段实施，外包圆可以作为保守的地图过渡方案，但细长 mob 可能被错误挡在窄通道外；应明确这是近似阶段，不视为新版碰撞完成。最终要覆盖转向过程与墙角，避免当前圆半径可通过、组合端部却穿墙的情况。

### 4.4 原客户端显示

服务端按 shape 判定物理，仍用现有协议的 mob type、display_radius、position 和 facing 驱动原客户端。不要把外包半径发成 display_radius，否则画面会随粗筛范围放大。没有证据要求给协议新增子形状字段，也不应在原客户端增加碰撞轮廓或 UI；本次图库是独立参考页面。

## 5. 实施顺序与验证

1. 在原服受控接触/录制中先校准 `R`、零朝向及状态变化。选择 Worker Ant 的两端、Beetle 的侧面、Crab 的纵横和 Starfish 的腕间空隙；对照同一实体的 wire radius、angle 和移动轨迹，而非仅看屏幕像素。
2. 引入离线形状包、静态窄相、世界/运动边界和旋转历史；中心单圆保持兼容路径。
3. 同步接入伤害 CCD、投射物 TOI、实体对去重与推挤，保持既有特殊过滤及冷却规则。
4. 接入出生、墙体、AI/冲刺/反冲/转向，移除临时保守地图近似，再启用所有非圆 mob。
5. 增加有区分度的模拟回归：偏心接触、两段交叉、Starfish 腕间未接触、相同外包半径的 Crab 侧向脱离、高速相对运动、纯旋转扫过、窄通道及多个子形状只触发一次伤害。按新几何改写 `world_spatial_constraints_test.cpp` 中依赖半径和的断言，并校验确定性回放。

现有录制可以提供比例、方向及协议参照；若录制时间早于本次资源变化，则不能用来证明新版碰撞已在原服生效。SVG 本身也无法决定质量、反冲系数、转动响应、特殊状态碰撞或墙体例外，剩余项目须通过当前原版证据验证。

## 6. 本次校验

```sh
python3 tools/mobs/collisions.py verify
python3 tests/mob_collisions_test.py
```

离线校验覆盖 84 个原件的长度/哈希、唯一完整 ID、参数重新提取和图库一致性。11 项测试覆盖独立构造的圆及水平/竖向/斜向胶囊、隐式 Q/T、相对坐标、错误语法/非圆形拒绝、overlay 变换拒绝、全量特征、损坏/缺失/重复清单，以及应用目录不存在时仍能使用冻结上下文验证。

运行时源码未改，本次未运行 C++ 模拟测试。提取工具在 [tools/mobs/collisions.py](../tools/mobs/collisions.py)，测试在 [tests/mob_collisions_test.py](../tests/mob_collisions_test.py)。后续应以校准后的数据包实施，不直接把当前候选归一化参数当已证实的世界单位常量。
