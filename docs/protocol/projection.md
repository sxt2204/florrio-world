# 当前构建的实体投影

本文适用于 2026-12-07 观测的 build `c9b02d71bd011d0b9e33907249e177901f06351b`。实现为 `server/wire/projection.hpp`、`combat_projection.hpp`、`equipment_projection.hpp`；唯一版本参数源是 `protocol/builds/c9b02d71.json`。迁移前本文原字节保存在 `reference/c9b02d71/evidence/content-update/baseline-docs/docs/protocol/projection.md`。

本版原世界消费者为 `f1411`，组件安装器为 `f2417`。逐字段原分支、目的偏移和独立消费链见 [原件字段审计](../../reference/c9b02d71/evidence/protocol/projection-fields.json)。本地支持范围是 **minimal radius+transform full 与47项已命名 sparse 字段**。原 sparse dispatcher 有117个分支；这不等于本地已命名或可跳过全部分支。旧版的未知成员类型、复合full mask不能套用到新版。

## 世界帧边界

外层 codec 解开后，S→C world_snapshot1 依次包含：

| 顺序 | 类型 | 含义 |
| --- | --- | --- |
| 1 | u8=1 | world_snapshot opcode |
| 2–4 | 各varuint | epoch、tick、客户端可靠请求累计ACK |
| 5 | varuint | blockBytes，从删除数量到实体u32零结束符为止 |
| 6 | 删除区 | varuint数量、一个skip u8、每项ROTL17编码的u32le完整handle |
| 7 | 两个u8 | 删除handle列表后的实体前reserved，本地均发0 |
| 8–9 | 实体记录、u32le=0 | 实体序列和结束符 |
| 10 | 两个u8 | 实体后skip，不计入blockBytes |
| 11 | 命令流 | 每项varuint应用tag及一条可靠命令；raw0结束 |
| 12–13 | 两个u8、varuint | 尾部skip及未命名值，本地均发0 |

本版 `transport.snapshot_entity_prefix_bytes=2`，相对 `4b854d78` 增加一个字节，位置在删除handle列表之后、首个实体handle之前，计入blockBytes。它与删除数量之后的单个skip字节分开。`transport.snapshot_trailer_bytes=2` 仍保持不变，位置在实体零终止符之后，不计入blockBytes。无删除、无实体时blockBytes=8；无内嵌命令时实体结束符之后仍需六个尾部零字节。不能把两个参数的边界互换。`8446a535` 及更早的分隔长度属于历史契约。

实体正文仅对严格较新的tick应用；旧tick路径依blockBytes跳过删除和实体，仍消费内嵌命令。内嵌命令tag为tick+1。世界回执只证明原件读到帧头；完整实体和画面需另行验收。

## 实体头与minimal full

记录先将完整handle执行ROTL17，再写u32le，随后写u8 header。原件先将handle执行ROTR17，再查询slot/generation；零终止符旋转后仍为零。原件将header **XOR243** 后解释：

| 解开后的bit值 | 行为 |
| --- | --- |
| 32 | full固定字段顺序 |
| 64 | arriving原生到达动画 |
| 1 | 跳过组件安装列表 |
| 8 | 安装列表使用固定u32le component mask |
| 4 | 读取组件的扩展完整成员 |

因此普通sparse/header243、full211、full+arriving147。非mask安装列表为递增component ID的正差分XOR1，raw1结束。mask模式使用**不旋转**的固定u32le，不能把这些header位当作field ID，也不能把handle编码用于component mask。

当前minimal full安装组件1(radius)和6(transform)，列表字节 `00 04 01`，等效mask为 **33/0x21**。正文仍为19字节，但顺序已变：

```text
f32 radius, u8 radiusFlags, f32 y, u32 ROTL17(parentHandle), u16 angle, f32 x
```

上一版为 `u8 radiusFlags, f32 radius, u32 parentHandle, f32 x, f32 y, u16 angle`。两版长度相同，按旧顺序发送仍会破坏坐标、父实体和插值状态。角度按 `2π/65535` 转换，宿主API始终使用普通世界(x,y)。首次掉落可用arriving147触发原生到达动画，已有实体不重复标记。

**`acceptedMasks` 仅为 `[33]`。** 本版录制读取器对其他compound full布局明确拒绝；历史build仍按各自已冻结规格读取其原有mask。初始实体先发受审minimal full，再用已命名sparse补齐外观、玩家、HUD、地图等组件。不得根据与旧版相同的总长度猜测新compound full边界。

## 当前服务使用的sparse字段

sparse先发header243及空组件流raw1，再按递增field ID写正差分XOR1，raw1结束字段流。字段会安装所属组件；未出现的字段保留旧值。下表完整列出本地47项字段相对 `4b854d78` 的迁移。

| 字段 | 旧ID → 新ID | wire payload | 所属组件 / 新ID |
| --- | --- | --- | --- |
| radius | 2 → 1 | f32le | radius / 1 |
| render_layer | 32 → 3 | u8 | style / 2 |
| render_flags | 31 → 4 | u8 | style / 2 |
| slot_flags | 30 → 5 | u8 | recharge / 3 |
| slot_recharge | 26 → 6 | varuint | recharge / 3 |
| slot_petals | 28 → 7 | 有索引的8个ROTL17编码handle | recharge / 3 |
| slot_health | 27 → 8 | u8 | recharge / 3 |
| slot_index | 25 → 9 | u8 | recharge / 3 |
| slot_counter | 29 → 10 | varuint | recharge / 3 |
| gaze | 6 → 11 | u8 | player / 4 |
| flower_flags | 4 → 13 | varuint | player / 4 |
| talents | 8 → 17 | 14字节位图 | player / 4 |
| equipment | 10 → 18 | equipment | player / 4 |
| health_flags | 16 → 24 | u8 | health / 5 |
| health | 17 → 25 | u8 | health / 5 |
| shield | 18 → 26 | u8 | health / 5 |
| position_y | 21 → 27 | f32le | transform / 6 |
| angle | 22 → 29 | u16le | transform / 6 |
| position_x | 20 → 30 | f32le | transform / 6 |
| petal_flags | 24 → 31 | u8 | petal / 7 |
| petal_descriptor | 23 → 32 | descriptor | petal / 7 |
| mob_state | 36 → 33 | u8 | mob_state / 8 |
| effect_flags | 48 → 34 | u16le | effects / 9 |
| status_labels | 51 → 36 | status_labels | effects / 9 |
| camera_y | 40 → 45 | f32le | view / 11 |
| death_source | 37 → 46 | death_source | view / 11 |
| view_flags | 39 → 47 | u8 | view / 11 |
| view_zoom | 45 → 49 | f32le | view / 11 |
| camera_x | 43 → 50 | f32le | view / 11 |
| view_follow | 42 → 52 | ROTL17编码的u32le | view / 11 |
| segment_leader | 94 → 53 | ROTL17编码的u32le | segment / 12 |
| monotonic_milliseconds | 63 → 56 | f64le | clock / 13 |
| unix_seconds | 65 → 57 | f64le | clock / 13 |
| web_flags | 55 → 59 | u8 | web / 14 |
| mob_descriptor | 46 → 62 | descriptor | mob / 16 |
| mob_flags | 47 → 63 | u8 | mob / 16 |
| loot_count | 58 → 65 | varuint | loot / 18 |
| loot_descriptor | 60 → 66 | loot_descriptor | loot / 18 |
| loot_flags | 59 → 67 | u8 | loot / 18 |
| portal_color | 100 → 91 | rgb | portal / 22 |
| name | 54 → 92 | NUL终止字符串 | name / 23 |
| name_metadata | 53 → 93 | NUL终止字符串 | name / 23 |
| projectile_type | 56 → 94 | varuint | projectile / 24 |
| projectile_flags | 57 → 95 | u8 | projectile / 24 |
| attached_source | 101 → 98 | ROTL17编码的u32le | attachment / 26 |
| petal_owner | 102 → 99 | ROTL17编码的u32le | attachment / 26 |
| map_resource | 34 → 101 | 两个varuint | region / 27 |

`descriptor` 为type varuint及非零type的rarity u8；其他变体见 `combat_projection.hpp`、`equipment_projection.hpp` 与字段审计。projectile_type94在线路上为varuint，之后缩窄存入原件u8，不能用内存宽度替换线类型。

health25/shield26、slot_health8/slot_index9、style layer3/flags4、camera_x50/y45均须按独立消费链区分。style新field3写component+12，是render_layer；field4写+13，是render_flags。HUD使用name92/component+12，metadata93写+24。同类型字段不能靠分支相似度互换。

mob_state33属于组件8，web_flags59属于组件14，分别由mob状态和蛛网绘制消费者确认。附着投射物依真实mob_state，不能给普通mob补一个web组件来绕过缺失查询。attached_source98与petal_owner99也不同：自由投射物保留owner、清空attachment并用世界坐标；附着投射物用attachment及相对坐标。

## 坐标、相机和时钟

transform X为field30/component+40，Y为field27/+12。parent的实体指针在component+16，+24为关联列表节点，不能作为实体指针读取。角度是field29。full线序为Y、parent、angle、X，sparse仍依字段ID排序，先Y后angle再X；API参数顺序仍是(x,y)。轴向由原 `f2592/f2593/f454` 的消费者确认，parent指针另由世界reader执行与fixed-integer审计确认。

相机X为field50/view+120，Y为field45/+40；`f1920` 的插值消费链确认两个轴。`camera_delta(view,x,y)` 仍接收(x,y)，在线路上先Y45再X50，对应tag `2c 04 01`。view_follow52不会自动补相机中心，spawn、移动、代际复用和恢复均需维护相机。zoom49、flags47独立；开始页flags4/follow0，Ready后flags0/follow player。

monotonic_milliseconds56和unix_seconds57均为f64，分别写ECS owner arena+40与+48。后者的43200秒周期由原 `f2598/f1096` 确认。不得把单调毫秒时钟和Unix秒时间互换。

## 地图、handle和验证

region组件本版移到27，通过map_resource101提供kind与seed。player的parent指向region，view的follow指向player。地图kind仍为training_grounds0、garden1、desert2、ocean3、jungle4、ant_hell7、sewers17、factory19；它与component/field ID分属不同编号空间。本版29张原地图与上一版逐字节相同，当前来源为 `reference/c9b02d71/embedded/maps/`。

本地逻辑handle低15位为slot，高位为generation；删除必须检查完整generation。动态实体、portal与HUD slot共用回收池，切图不能重置分配游标并与现存slot冲突。在线路上，本版应用层typed `I`执行ROTL17编码、ROTR17解码，覆盖实体记录头、删除列表、full parent及sparse引用。上述slot/generation仅对解码后的逻辑handle解释。原件未命名u32状态和可靠命令中的typed `I`也遵循同一值变换；该规则不是所有u32le载荷的通用规则，component mask保持原始值，varuint和浮点数也不旋转。范围依据为 `reference/c9b02d71/evidence/protocol/fixed-integer-audit.json`。

`reference/c9b02d71/evidence/protocol/world-runtime-samples.json` 记录追加导出后的原 `f1452` ECS constructor、`f3986` 入队及 `f1411` 世界reader执行：非零handle与full parent正确建立引用；非零删除在前后不同reserved字节下仅移除目标；sparse parent、相机、view follow、segment leader、UTF-8 name/metadata及map resource写入预期存储。原code/data section哈希保持不变，host imports除内存复制外为inert；探针未运行main、真实UI或网络。它验证这些输入和存储值，不证明全部117个分支或完整渲染。

实际原件探针、原生测试、录制回归和浏览器结果见 [本次迁移报告](../../reports/client-update-2026-12-07.md)。静态字段审计本身不证明全部原UI通过。历史录制继续携带各自build，NOV30、DEC04、DEC06别名保留原身份；CURRENT由 `data/client.json` 选择。
