# 当前构建的实体投影

本文适用于 2026-12-04 观测的 build `367f7f58cf1d58cdab9c5375804f83d84adb471f`。实现为 `server/wire/projection.hpp`、`combat_projection.hpp`、`equipment_projection.hpp`，版本常量集中在 `protocol.hpp`。机器可读字段与原指令范围见 [projection-fields.json](projection-fields.json)，八项同构字段的语义纠正见 `reference/2026-12-04/evidence/client-update/semantic-field-corrections.json`。旧117项字典与旧文档保存在该快照的 `baseline-docs/`，不能混作新版本的确认表。

## 世界帧边界

外层 codec 解开后，S→C world_snapshot1 按以下顺序读取。新世界消费者为 `f1434`，应用分发为 `f4246`，内嵌命令消费者为 `f1969`。

| 顺序 | 类型 | 含义 |
| --- | --- | --- |
| 1 | u8=1 | world_snapshot opcode |
| 2 | varuint | epoch |
| 3 | varuint | tick |
| 4 | varuint | 客户端可靠请求累计 ACK |
| 5 | varuint | blockBytes，从删除数量开始到实体 u32 零结束符为止 |
| 6 | 删除区 | varuint 数量，一个 skip u8，每项 u32le 完整 handle |
| 7 | u8 | 第二个 skip，当前发0 |
| 8 | 实体记录 | 下文定义 |
| 9 | u32le=0 | 实体序列结束 |
| 10 | u8 | 第三个 skip，当前发0，不计入 blockBytes |
| 11 | 命令流 | 每项 varuint 应用 tag及一条 `f1969` 命令；raw0结束 |
| 12 | 两个 u8 | skip，当前发0 |
| 13 | varuint | 原件消费但业务含义未确认，当前发0 |

skip 字节不能仅因本地发0就命名为保留 flag。无删除、无实体时 blockBytes=7。实体零结束符之后仍有五个尾部零字节，不能截断。原件最终按消费游标重新 XOR 缓冲；不完整尾部可能改写相邻排队消息，而不只是丢失本帧。

实体正文仅对严格较新的 tick 应用；旧 tick 路径按 blockBytes 跳过删除和实体，再消费内嵌命令。不能只计算删除区长度。内嵌命令 tag使用 tick+1，使效果只在其投影比旧最大 tick 新时生效；可靠命令的 payload仍按消费者完整读取。世界回执只证明帧头被读到，完整画面另需原客户端验证。

## 实体头和初始 full

每条记录先写 u32le 完整 handle，再写 u8 header。新原件把 header XOR68 后解释：

| 解开后的 bit | 行为 |
| --- | --- |
| 1 | full固定字段顺序 |
| 2 | 标记 arriving，写 entity+56 bit0 |
| 8 | 跳过组件安装列表 |
| 64 | 安装列表改为固定 u32le component mask |

因此普通 sparse/header68、full69、full+arriving71。非 mask模式使用递增 component ID：对正差分 XOR1后写varuint，raw1结束。mask模式读固定四字节 u32le并清除高两位；不能写成varuint。

当前唯一支持的 full schema是组件2(radius)和7(transform)，列表编码 `03 04 01`，等效固定mask为 `0x42`。其正文严格为：

```text
u8 radiusFlags(0), f32 radius, f32 x, u32 parentHandle, f32 y, u16 angle
```

该顺序来自新 `f1434` 函数内6508..6982行；不能以 sparse字段顺序推导 full。角度按 `2π/65535` 转换，坐标用普通世界(x,y)。半径必须在初始full中建立：原件会在初次未启用插值时把目标半径复制到前值。直接在新组件上 sparse radius25会从0插值，可能让原花朵绘制函数计算负半径；初始appearance省略重复radius字段。

首次出现的掉落可用arriving71触发原生到达动画。普通spawn与已有实体不重复标记。其他组件的完整full正文尚未确认，helper不猜测写入。

## 当前服务使用的 sparse字段

sparse先发header68和空组件流raw1，然后按递增field ID写差分XOR1；raw1结束字段流。字段会安装其所属组件，未出现的字段保留旧值。当前确认范围为服务实际发送的44项，非完整117项对应表。

| 字段含义 | 新ID | wire payload |
| --- | --- | --- |
| slot counter/flags/recharge/health/index | 1/2/3/4/5 | varuint/u8/varuint/u8/u8 |
| radius | 8 | f32 |
| petal descriptor/flags | 9/10 | type varuint及非零type的rarity u8 / u8 |
| health/shield/health_flags | 11/12/13 | 各u8 |
| gaze/flower_flags | 14/15 | u8/varuint |
| equipment/talents | 22/25 | 见equipment_projection.hpp |
| render_layer/render_flags | 27/28 | 各u8 |
| position_x/position_y/angle | 29/31/32 | f32/f32/u16 |
| projectile_flags/projectile_type | 33/34 | u8/varuint |
| mob_state | 35 | u8 |
| petal_owner/attached_source | 43/44 | 各u32le完整handle |
| effect_flags | 50 | u16 |
| mob descriptor/flags | 57/58 | type varuint及非零type的rarity u8 / u8 |
| web_flags | 59 | u8 |
| view_zoom/camera_x/view_flags | 61/62/63 | f32/f32/u8 |
| death_source | 65 | variant，见combat_projection.hpp |
| view_follow/camera_y | 67/68 | u32le handle/f32 |
| map_resource | 70 | kind varuint及seed varuint |
| name/name_metadata | 80/81 | 各NUL终止字符串 |
| unix_seconds/monotonic_milliseconds | 83/85 | 各f64 |
| portal_color | 99 | 三个RGB u8 |
| loot_descriptor/flags/count | 100/101/102 | variant及descriptor/u8/varuint |

同类型字段不能只凭相似分支匹配：render_layer27写style+12，render_flags28写+13；petal_owner43写entity+136，attachment44写+148；Web59与mob_state35使用不同组件。以上三对与相机一对均经过原生消费者核对，最终语义优先于归档中的初始候选表。

## 坐标和相机的消费者证明

transform字段29写+12并更新+160，经 `f2596` 写+72、`f2597` 第一坐标输出、`f452` 写世界缓存+360，为X。字段31写+28并更新+176，经同一路径的+104及第二坐标输出，写世界缓存+368，为Y。full顺序因此为X、parent、Y，sparse顺序为X、Y、angle。

相机在新版的含义与旧布局不同：field62写view+48，是X；field68写view+144，是Y。`f1971` 函数内9720..9813行把+48插值到local31、+144到local32；10231..10266行以地图width和viewport width计算横向界限，10299..10330行将local31钳制到该横向范围。这一消费路径直接证明+48为X。按旧版把+48当Y，会让Garden角色落在画面外，光标在中心时持续向对角线移动；训练场X=Y可能掩盖错误。

`camera_delta(view,x,y)`因此按62/X、68/Y排序。原件不会仅由follow67自动补相机坐标，spawn、移动、代际复用及恢复都必须同时维护相机。zoom61和flags63是独立字段；开始页flags4、follow0，Ready后flags0、follow为player，与player创建在同一权威tick提交。

## 地图、handle和验证边界

region实体建立原点transform，并用map_resource70提供嵌入资源kind与seed；player的parent指向region，view的follow指向player。地图kind仍为training_grounds0、garden1、desert2、ocean3、jungle4、ant_hell7、sewers17、factory19；完整原件名称表见字段字典。地图kind与field ID不是同一编号空间。地图几何来自当前快照 `reference/2026-12-04/embedded/maps/`。

本地handle低15位为slot、高位为generation；常用player32769、view32770、region32771，player下一代为65537。原件删除时校验完整generation，旧删除不能移除新代实体。动态实体、portal和HUD slot共用回收池，删除提交后下一代handle加32768；地图切换不能重置分配游标而与现存slot冲突。

当前原生wire测试覆盖原件500个codec样本及distinct X/Y、clock、camera、view、style、owner、Web和slot布局。运行时通过结论以当前build的浏览器报告为准，历史旧build的截图与通过列表不能替代本次回归。静态原件、REA与WAT身份见 [codec.md](codec.md)，具体字段分支范围见 [projection-fields.json](projection-fields.json)。
