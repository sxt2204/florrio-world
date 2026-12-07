# 当前构建的实体投影

本文适用于 2026-12-07 15:00:55（Asia/Shanghai）观测的 build `8dc46ade67d906996cddb2913fa0dda2966e98be`。官方发布日期未知。唯一版本参数源为 `protocol/builds/8dc46ade.json`，服务端通过语义 helper 编码，录像逐连接选择原 build。迁移前文档保存在 `reference/8dc46ade/evidence/client-update/baseline-docs/`。

原世界消费者为 `f1455`，组件安装器为 `f2197`。[字段审计](../../reference/8dc46ade/evidence/entity/projection-fields.json)、[组件安装器](../../reference/8dc46ade/evidence/entity/component-inventory.json)和[精确边界](../../reference/8dc46ade/evidence/entity/protocol-anchors.json)记录原分支及 SHA-256。本地支持47项已命名 sparse 字段和 minimal radius+transform full；其他复合 full 明确拒绝。

## 世界帧边界

外层 codec 解开后，world_snapshot1 包含 `epoch、tick、请求ACK、blockBytes`（均为varuint），随后为：

```text
deletionCount:varuint
reserved:2 bytes
deletedHandles:typed I[count]
reserved:2 bytes
entityRecords
zeroHandle:typed I=0
```

以上均计入 `blockBytes`。删除数量之后的 `snapshot_deletion_prefix_bytes` 从1变为 **2**；删除handle之后的 `snapshot_entity_prefix_bytes=2` 保持不变。空块长度为 **9**。块外仍有 `snapshot_trailer_bytes=2`，再接 `tick+1` tag 与内嵌命令，raw0终止，最后为两个skip字节和一个varuint0。三个间隔不得合并或互换。

旧tick路径可依blockBytes跳过实体后继续消费命令。世界回执只证明原件读到帧头；实体状态、输入方向和画面另行验证。

## 实体头与 full

记录先写完整handle，再写header。原件将header **XOR237** 后解释：

| bit | 行为 |
| ---: | --- |
| 32 | full固定成员 |
| 64 | arriving原生到达动画 |
| 8 | 省略组件安装列表 |
| 4 | 组件列表为原始u32le mask |
| 16 | 扩展完整成员 |

普通 sparse header=237，full=205，full+arriving=141。非mask列表使用递增component ID的正差分XOR1，raw1结束。minimal full为组件 **1(radius)、7(transform)**，列表 `00 07 01`，等效原始mask **65/0x41**。

```text
f32 radius, u8 radiusFlags, f32 x, typed I parentHandle, u16 angle, f32 y
```

**本次坐标语义确实变化**：c9的full线序为Y、parent、angle、X；新版为X、parent、angle、Y。两版坐标raw offset相同，但新版把raw+12接到X插值target+160，把raw+40接到Y target+176。[轴向审计](../../reference/8dc46ade/evidence/entity/axis-audit.json)通过原 `f2593/f2594/f454/f1496` 追踪到矩阵平移X/Y，并实际执行full及sparse。不能按旧raw offset或相同总长度推断语义。

`acceptedMasks=[65]`。不套用其他版本的compound full schema；初始实体以minimal full建立，再用已命名sparse补齐。角度仍按 `2π/65535` 转换；宿主API使用普通世界(x,y)。

## Sparse 字段

先写header237及空组件流raw1，再按递增field ID写正差分XOR1，raw1终止字段。遗漏成员保留原值。下表旧ID属于c9b02d71；类型 `B/H/I/f/d` 分别为u8/u16le/typed u32/f32le/f64le。

| 字段 | c9 ID → 新ID | wire类型 | 组件 / 新ID |
| --- | --- | --- | --- |
| radius | 1 → 1 | f | radius / 1 |
| health_flags | 24 → 3 | B | health / 2 |
| health | 25 → 4 | B | health / 2 |
| shield | 26 → 5 | B | health / 2 |
| petal_descriptor | 32 → 6 | descriptor | petal / 3 |
| petal_flags | 31 → 7 | B | petal / 3 |
| slot_health | 8 → 8 | B | recharge / 4 |
| slot_petals | 7 → 9 | indexed_handles8 | recharge / 4 |
| slot_index | 9 → 10 | B | recharge / 4 |
| slot_recharge | 6 → 11 | varuint | recharge / 4 |
| slot_counter | 10 → 12 | varuint | recharge / 4 |
| slot_flags | 5 → 13 | B | recharge / 4 |
| render_layer | 3 → 14 | B | style / 5 |
| render_flags | 4 → 15 | B | style / 5 |
| gaze | 11 → 17 | B | player / 6 |
| flower_flags | 13 → 19 | varuint | player / 6 |
| talents | 17 → 26 | bytes14 | player / 6 |
| equipment | 18 → 28 | equipment | player / 6 |
| position_x | 30 → 29 | f | transform / 7 |
| angle | 29 → 31 | H | transform / 7 |
| position_y | 27 → 32 | f | transform / 7 |
| mob_state | 33 → 44 | B | mob_state / 9 |
| portal_color | 91 → 45 | rgb | portal / 10 |
| monotonic_milliseconds | 56 → 46 | d | clock / 11 |
| unix_seconds | 57 → 48 | d | clock / 11 |
| name | 92 → 52 | string | name / 12 |
| name_metadata | 93 → 51 | string | name / 12 |
| camera_x | 50 → 55 | f | view / 14 |
| view_follow | 52 → 56 | I | view / 14 |
| view_zoom | 49 → 57 | f | view / 14 |
| view_flags | 47 → 60 | B | view / 14 |
| death_source | 46 → 62 | death_source | view / 14 |
| camera_y | 45 → 63 | f | view / 14 |
| segment_leader | 53 → 65 | I | segment / 16 |
| mob_descriptor | 62 → 68 | descriptor | mob / 18 |
| mob_flags | 63 → 69 | B | mob / 18 |
| projectile_type | 94 → 70 | varuint | projectile / 19 |
| projectile_flags | 95 → 71 | B | projectile / 19 |
| effect_flags | 34 → 79 | H | effects / 21 |
| status_labels | 36 → 81 | status_labels | effects / 21 |
| loot_count | 65 → 89 | varuint | loot / 23 |
| loot_descriptor | 66 → 90 | loot_descriptor | loot / 23 |
| loot_flags | 67 → 91 | B | loot / 23 |
| map_resource | 101 → 92 | pair | region / 25 |
| web_flags | 59 → 100 | B | web / 27 |
| attached_source | 98 → 101 | I | attachment / 28 |
| petal_owner | 99 → 102 | I | attachment / 28 |

`descriptor` 为type varuint及非零type的rarity u8；`projectile_type` 是varuint，尽管原件缩窄存成u8。复杂payload边界见[字段字典](projection-fields.json)与原始执行样本。

health4/shield5、slot_health8/slot_index10、render_layer14/render_flags15按独立消费者区分。HUD主名name52写component+24；metadata51写+12。原f1276实际执行和后续原生文本缓存链均已核对，不能沿用旧槽位含义。mob_state44与web_flags100属于不同组件；attached_source101和petal_owner102也不可互换。

## 坐标、相机与时钟

transform **X29/raw+12，Y32/raw+40**；sparse线序为X、angle31、Y。parent解析后的实体指针位于transform+16，+24为关联列表节点。

相机 **X55/view+16，Y63/view+144**，独立于transform raw槽位。view_follow56不会自动补齐相机中心；spawn、移动、代际复用与恢复均需同步相机。camera_delta(view,x,y)在线路上先X55后Y63，tag为 `36 09 01`。zoom57与flags60独立；开始页flags4/follow0，Ready后flags0/follow player。

两个时钟均为f64：field46写clock+24，field48写clock+48。field48的Unix秒与43200秒周期由原消费者确认；field46经相同ECS+1388 owner进入原Target Dummy计时缓存，累计伤害除以 `(current-start)/1000` 得到DPS。[时钟审计](../../reference/8dc46ade/evidence/runtime/clock-audit.json)保存直接指令与原内存的Dummy本地化键；毫秒绝对起点及动画时钟转移不在本次证明范围。

应用层typed `I` 继续对逻辑值ROTL17后写little-endian，原件读后ROTR17，覆盖完整handle、删除列表、parent与sparse引用。原始component mask、物理压缩长度、varuint和浮点数不旋转。逻辑handle低15位为slot，高位为generation；删除需匹配完整generation。

region25的map_resource92提供kind及seed，player.parent指向region，view.follow指向player。29张地图与c9逐字节相同，当前来源为 `reference/8dc46ade/embedded/maps/`。

## 验证边界

[世界原函数样本](../../reference/8dc46ade/evidence/entity/world-runtime-samples.json)八例覆盖全部47项命名字段、非零删除及前后不同reserved字节、full mask/skip-list标志、UTF-8 name/metadata、引用、时钟写入、原生轴计算及HUD名称consumer。派生探针只追加导出；原code/data section哈希保持不变，未运行main、真实UI或网络。原函数值验证不代替画面验收。

新版真实浏览器、原生测试与历史录像结果见[迁移报告](../../reports/client-update-8dc46ade.md)。历史build规格、录像和报告保持原身份。
