# 玩法修复与原生显示核对

适用客户端：`52618caec8c835bda88ce34c17aa6214ef3f7f84`。
原始材料为 `reference/52618cae/client.wasm`、同目录 `exports/petals.jsonl`、
`exports/mobs.jsonl`，以及 `reference/wiki/en` 中的当前页面。

## 证据记录

| 项目 | 依据与实现 |
| --- | --- |
| 1、2 公会 | 按用户要求，名单按 Leader、在线、离线排序，各组内昵称按 ASCII 不区分大小写排序；在线位 4 与同地图可组队位 32 独立。原生公会名单、跨图实体引用及按钮由 `test:social` 验证。 |
| 3 Magic Eye / Relic | 原件 `f616` 调用 `f1008` 时，外观标记 byte9 bit2 控制两眼的 type87；对应外观值 1024。Relic 使用 byte8 bit7，即 128。`test:wearables` 同时装备两者，验证值 1152 和实际原生画面。 |
| 4、补充 XP | 按用户要求，XP、图鉴、loot 使用同一份贡献排名、伤害门槛、结算时队伍扩展与金字塔照明判定。随机掉落为空仍有 XP 和图鉴；死亡、离线不增加排除条件。 |
| 5 吸附 | 按用户指定开启 Wing、Lightning、Heavy，关闭 Magnet；沿用已有吸附运动与空间查询。 |
| 6 伤害数字 | 原生伤害命令只发给伤害归属账号；保留命中闪光。双人会话分别验证本人及他人造成的普通怪和 Dummy 伤害。 |
| 7 Poo | 获取新目标时仍应用缩短范围，维持已有目标时使用原本的保持范围。回归覆盖装备 Poo 后超过原仇恨记忆时间仍保持追击。 |
| 8 Pharaoh 图鉴 | 原件有 type78 的原生图鉴。实际击杀 Super Pharaoh，经过完整 8 秒 Undead 后保存计数和 XP，重启后恢复；浏览器核对原生 Gallery 的法老造型、名称 `Beetle`、王冠描述和 8 秒 Undead 提示。 |
| 9 Dandelion | 按用户要求，副本像 Light 一样占用连续轨道位置。 |
| 10 Privet | 原件 `ExtraPoison=0.2`；英文 `petals/Privet_Berry.md` 说明每次命中即时结算目标现有毒 DPS 的 0.2 秒，接触一次即破碎。无自身基础毒，也不再次应用毒天赋倍率。 |
| 11 Chip | 原件 `Evasion≈0.9`；英文 `petals/Poker_Chip.md` 明确作用于花瓣自身，排除闪电伤害。统一进入闪避判定，避免重复随机判定。 |
| 12 Card | 原件 `Health4` / `Damage4` 对应黑桃、梅花、红心、方块；英文 `petals/Card.md` 规定初始黑桃、死亡后随机重选。原生 `f2594` 用 `((handle >> 15) ^ handle) & 3` 选花色，服务器分配匹配句柄，保留原绘制。 |
| 13 Moon | 英文 `petals/Moon_Rock.md` 给出半径 Common25..Eternal/Unique225、其他非穿戴花瓣绕 Moon。按用户要求补实体碰撞与 Bubble 的唯一推动目标；Magic Bubble 也使用同一锚点。 |
| 14 花形怪名字 | Mob 通过原生物种描述显示；不发送玩家名牌内容。双视角核对 Mecha Flower、Gambler、Digger。NPC 等其他实体保留原有名字。 |
| 15 Second Chance | 按用户要求，Continue 后的新生命重置冷却；直接重生和退出生命后重新 Ready 均覆盖。 |
| 16 密道 | 按用户要求，密道不再取消玩家实体碰撞与击退。Burrow 的地下规则独立保留。 |
| 17 Nazar | 按用户要求，仅物理伤害使用与消耗 Nazar 充能；毒和闪电均保留完整伤害及原充能数。 |
| 18 生产随机数 | Host 的主世界与 Router 新建地图、Crystal Room、Termite Mound 均注入系统随机种子。显式种子的测试、录像重放继续可复现。 |
| 19 Lightning | 按用户要求，后续跳跃与 Battery 共用 300 的连锁距离，并按前后目标身体边缘计算；保留首次接触目标。 |
| 20 Mummy / Totem | 按用户后续指示保留现状：Mummy Beetle 不增加 Totem 层数，其他怪物仍可增加。 |
| 21 Unique 怪物 | 按用户要求，缺失的数值与属性逐字段从同种 Eternal 补齐；原件明确的 Unique 闪电跳数、Undead 时间等优先。移除 Sandstorm 的单独生成器覆盖。 |
| 22 Pharaoh Crown | 原件召唤说明指定 Mythic Mummy Beetle，Unique Crown 不继承自身 Unique 品质。 |
| 23 Ant Egg | 按用户要求，普通、火蚁、白蚁蛋被击杀时只作一次 10% 判定，在死亡中心生成对应 baby，立即激怒并追击最后攻击者。Queen 活蛋的定时孵化流程独立保留。 |

## 回归入口

- `tests/native/gameplay_fixes_test.cpp`：吸附、Poo、Moon、密道、Second Chance、Privet、Chip、Card、Nazar、Lightning、三种 Egg、Crown 与 Mummy/Totem。
- `tests/native/social_rewards_test.cpp`：贡献门槛、前 4 / Super、Unique 前 15 / Eternal 不限名次、同世界队伍、死亡和离线资格、独立掉落与 XP。
- `tests/native/world_session_test.cpp`：伤害归属、花形怪名牌、Pharaoh 实际击杀、图鉴/XP 持久化与重启恢复。
- `tests/native/session_test.cpp`：Card 句柄花色跨代际回收、重复删除和跳过槽位的再利用。
- `tests/native/catalog_test.cpp`：Unique 继承及显式覆盖。
- `tools/client/wearables-test.mjs`、`face-test.mjs`、`social-test.mjs`、`gallery-fixes-test.mjs`：真实原客户端显示。

本地浏览器截图与报告在 `reports/local/wearables`、`faces`、`social`、`gallery-fixes`。
这些回归验证本项目实现与固定原件的兼容；用户指定规则不作为原服算法的独立测量结论。

## 验证结果

- 完整原生构建与 CTest：49/49 通过，包含性能回归。
- 原客户端浏览器回归：wearables、faces、social、gallery-fixes 均通过。
- catalog、behaviors、protocol 生成物检查及 `git diff --check` 通过。
- JS 单元测试：80/84 通过；剩余断言为 worker 数期望 0、实际 3，两处 schema 期望 31、实际 32，以及 frozen JS fixture 的文件身份不一致。相关断言与客户端资产未在本次修改；health 的构建来源校验已通过。
