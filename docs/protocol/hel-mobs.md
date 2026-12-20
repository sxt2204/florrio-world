# Hel mobs、Mark 与原生入口证据

本次覆盖 Hel Beetle（55）、Hel Spider（58）、Hel Centipede 头/体（59/60）、Hel Wasp（61）、Gambler（63），以及能替换任意地图 mob 的 Square（18）。不使用旧版 Hel 页面、历史数值或非本体条目作为当前规则。

完整十档数值、掉落基础概率、特殊属性、已合并运行时行为见 [hel-mob-parameters.json](evidence/hel-mob-parameters.json)。其中还包含 Gambler 装备、Corruption、Missile 和 Mark 的十档参数，避免将 Card 的四种花色属性丢失。原始客户端增量及其 `exported` / `empty` / `missing` 状态仍保存在 [catalog.json](../../data/catalog/catalog.json) 中。

## 来源与适用范围

优先级为当前原客户端提取物、当前英文 wiki、当前中文 wiki。行为依据如下：

- `reference/52618cae/exports/mobs.jsonl`、`petals.jsonl`：生命、伤害、护甲、毒、导弹属性、掉落基础概率、Mark 激活与禁足时间。
- 英文 `mobs/Hel_Beetle.md`、`mobs/Hel_Spider.md`、`mobs/Hel_Centipede.md`、`mobs/Hel_Wasp.md`、`mobs/Square_(Mob).md`。
- 英文 `petals/Gambler.md`：该文件目录分类有误，正文确为当前 Gambler mob；其英文规则优先于中文页面。
- 英文 `petals/Corruption.md`、`petals/Dark_Mark.md`；中文 `mobs/赌徒.md` 仅作补充。
- `data/local/recording/Hel`：原生实体形态、尺寸、轨迹、挂点、花瓣组成与可观测时间。

录像与当前客户端 build 均为 `52618caec8c835bda88ce34c17aa6214ef3f7f84`。录像 `events.ndjson` 的 SHA-256 为 `70d6f62f6a6f0b2b7c99424316baf928629db8bee348abd43342a8497f65025a`。

[hel-mob-audit.json](evidence/hel-mob-audit.json) 为有界实体审计，包含 3,600 个实体、8,374 个有时间戳的 tick。通用导出器仍将该 session 标为 `page:28308:factory`，这只是旧分组名称，不代表 Factory 录像。导出诊断为 23,907 帧、8,378 个 world 帧、386,435 行实体观测、7 个被拒绝的扫描候选、87 个未完全识别 reliable 帧和 2 个 frame error。所有 world command 尾部仍为未完全识别；这份结果不能当成完整权威 replay。

仅复用已有功能性读取器，并追加 [公开实体成员布局](evidence/hel-full-component-readers.json)。不持久化名字、原始帧、认证信息或 combat-number 值。未知边界停止顺序读取，额外候选受实体边界、注册表和几何校验约束。

录像中出现 Common–Ultra（0–6），没有 Super/Eternal/Unique、massive Centipede、Square 或 Super 巨网。其余档位的显示数值来自当前客户端；高档特殊行为来自当前 wiki，具体未测定时间和范围使用显式本地参数。

## 当前客户端数值

以下为 Common 值；完整十档见参数 JSON。毒格式是总量 / 每秒值，不是总量 / 持续秒数。

| Mob | HP | 接触伤害 | 护甲 | 额外属性 | 掉落基础概率 |
| --- | ---: | ---: | ---: | --- | --- |
| Hel Beetle | 150 | 30 | 1 | — | Dice 0.1；Egg 0.02；Mark 0.01 |
| Hel Spider | 150 | 15 | 1 | 毒总量 80，30/s，持续 8/3 s | Card 0.1；Mark 0.01；Third Eye 0.01 |
| Hel Centipede 每节 | 50 | 30 | 1 | 通常共十节 | Domino 0.01；Mark 0.001 |
| Hel Wasp | 60 | 50 | 1 | 每枚导弹 HP 2.5、伤害 5 | Missile 0.75；Chip 0.1；Mark 0.01 |
| Gambler | 100 | 15 | 1 | 同档真实赌博花瓣 | Corruption 1；Chip/Card/Dice/Domino 各 0.25 |
| Square | 35 | 10 | 1 | 全图稀有替换 | Square 1 |

`baseChance` 不是所有 mob / petal 稀有度组合的最终掉率；仍使用现有客户端推导的掉落分布与 droppable 限制。客户端浮点原值优先于 wiki 展示的四舍五入值，例如 Super Beetle HP 保留 `656099968`。

客户端 rarity 对象是顶层增量：未出现的 XP、reload 等字段继承，出现的 tooltip 整体替换。Unique 的空对象继承 Eternal 值但保留 `empty` 状态。Centipede body 没有独立导出数值，保留 `name-only` / `missing` 来源，运行时每节战斗数值、XP 与掉落表继承头部，不能伪造独立客户端记录。

## 尺寸与移动观测

| Mob | Common 归一化半径 | 稳速拟合（单位/s） | 备注 |
| --- | ---: | ---: | --- |
| Beetle | 40 | 360 | 追击转速上限拟合 1.4 rad/s |
| Spider | 17 | 336；Legendary+ 420 | 高档加速在录像中可见 |
| Centipede | 各节不同 | 空闲 25；追击 420 | 观测归一化半径约 27.537–54.926 |
| Wasp | 30 | 空闲 85；追击 300 | 射击有反冲 |
| Gambler | 25 | 312 | 此次将原 fallback 半径 30 修正为 25 |

稳速筛选使用八个相邻显式 tick、同 health/state/full epoch、有效 5–100 ms 时间间隔，且速度最大/最小小于 1.02。该筛选只衡量稳定移动阶段，不能据此证明不存在停顿或恢复原服的状态机常量。Beetle 健康追击转速含 5,317 对相邻 tick，p50=1.39923、p99=1.40188、最大=1.40368 rad/s，支持 1.4 的上限拟合。

审计还单独保留完整健康 state0 速度分布：Beetle 70,682 对相邻 tick 的 p50=34.625、p90=115.65、p99=124.97；Spider 14,133 对的 p50=31.5157、p90=113.53、p99=121.84 单位/s。少量稳定 state0 窗口仍接近追击速度，属于状态过渡尾部，不能拿来声称空闲巡航与追击同速。两者空闲采用本地调优 120 单位/s、停顿概率 0.3、换向间隔 1.2–3.5 s，以保留慢速、停顿和换向；速度分布本身不能唯一确定这些状态机参数。

## 各 mob 行为

### Hel Beetle

发现目标后追击，转弯很慢；攻击前在预测落点显示原生红色脉冲五芒星，随后传送。目标点在预告产生后保持固定。原生预告为 projectile type **10**，layer 7、render flags 0，半径与 Beetle 相同，使用静止世界坐标，并由 component 27 指向 Beetle。component 19 是 Centipede head marker，不能用于传送预告。

录像有 117 个预告，其中 115 个可跟踪到 health-zero；首见至归零 p50=1.20530 s、p99=1.24247 s、最大=1.244652 s，采用 1.25 s 预告拟合。可见性可能晚于出生，因此最短首见时长不是最短施法时间。重复预告含离屏及仇恨重置，不能用来推定周期。

落地使用一次位置跳变；该 tick 暂停常规行走，重置接触扫描起点、旧反冲位移和移动速度，随后仍可在落点发生普通接触。投影保留逐次递增的 `teleport_revision`，使跨过若干模拟 tick 的发布也能检测瞬移，并在同一快照的坐标记录之后嵌入原生 **command 83**。原客户端 `f2418` 对此命令解析当前代际的实体 handle，再调用 `f2547` 消费待更新坐标，并将 X/Y/angle 插值起点直接设到终点。普通移动由 `f1251` / `f2548` 进行 120 ms 插值；`hel-beetle-native-instant-teleport` 原 Wasm 样例确认普通移动 60 ms 时位于中点，command83 可立即终止正在进行的插值或直接消费尚未更新的落点，60 ms 后仍位于落点，过期 handle 代际无效。证据保存在 [npc-runtime-52618cae.json](npc-runtime-52618cae.json) 及当前命令清单。

本地参数：周期 5 s、预测 1.25 s、范围 3200、仇恨半径 900、仇恨半径逐档系数 1.3、movement response 10；空闲调优见上表后说明。传送周期、目标身份和预测时间都未从录像中恢复；已有预告是否因受伤或失去仇恨取消也不确定，目前提交预告时的落点。

### Hel Spider

主动直追，仇恨范围明显大于普通 mob，Poo 不能消除其远距离发现能力。接触施毒；Web / Electric Web 对其既无减速也无伤害。Legendary+ 留下普通网，Super+ 另有停止、原地旋转、产生巨网的动作。

录像恢复 305 个 owner 可验证的网，仅出现 Legendary–Ultra：原生 web_flags=0、layer 2、render flags 8；半径为来源 Spider 半径的 0.7。43 个网可观测首见至 health-zero，p50=9.96971 s、p99=10.03909 s，采用 10 s 寿命；连续首见间隔约 0.6 s，作为留网节奏拟合。

本地参数：Super 巨网半径 500、寿命 10 s、准备 0.3 s、旋转 1.5 s / 三圈、周期 8 s；仇恨半径 1500、逐档系数 1.3、response 10；空闲调优为 120 单位/s、停顿概率 0.3、换向 1.2–3.5 s。录像没有 Super，不能把巨网数值称为原服恢复值。空闲保留英文 wiki 的慢速随机直线、停顿并换向。

### Hel Centipede

普通链共十节，即一头九体。仅头部负责仇恨和追击，各体跟随前一节；中间节死亡后断成两链。Pincer 命中头部会减速全链，命中 body 不能反过来减速头部。每节有独立生命与奖励。只有头部接受出生位置的实体避让检查；body 遇墙不生成。

原生 component 28 指向前一节，component 27 指向整链头部。审计确认六条十实体完整链和一条三实体部分链；owner=32795 是中立 sentinel，不应合并成巨大假链。

Common–Rare 有极小概率生成最多五十节的 massive 链（wiki）。录像没有该变体；本地采用概率 1%、总节数在 11–50 均匀取样，并受实体容量限制。每节半径采用 27.5–55 均匀拟合；端点及分布不是已测得的原服随机分布。断链后仇恨保留的精确规则不确定。

### Hel Wasp

嘴部装载五颗可独立受伤的牙齿导弹，释放时继承来源朝向加局部角度，此后直线飞行并使 Wasp 后退。原生 projectile type **9**，导弹半径为 4 × rarity 尺寸系数；直线速度样本中位数 600.0166，采用 600 单位/s。嘴部挂点及角度按 Common 归一化：

| 挂点 (x,y) | 相对角度范围（rad） |
| --- | --- |
| (24,18) | [0,0.2] |
| (20,12) | [-0.5,-0.3] |
| (16,2) | [0.1,0.3] |
| (18,-9) | [-0.2,0] |
| (24,-16) | [0.2,0.4] |

暂存于后方 (-20,0) 的新弹是定位前的 placeholder，不是第六颗牙。稀疏更新常把一轮五发拆到不同 tick；306 个释放组中仅四组一次显示五发，不可将所有组都计作独立完整 volley。

重复释放间隔中位数为 Common 1.80189 s、Unusual 1.79367 s、Legendary 1.28557 s、Ultra 1.01681 s。采用各档间隔 `[1.8,1.8,1.7,1.5,1.3,1.15,1,1,1,1]` s：Rare 仅单样本，Epic/Mythic 为插值，Super+ 延续最高观测档，均须保留拟合性质。角度范围已观测，但范围内均匀 jitter 是本地分布选择。范围 3200、反冲 140、重装 0.55 s、首次攻击 0.5 s、仇恨半径 900 / 逐档 1.3、response 10 仍为本地值。

### Gambler

当前英文页明确：攻击任何可见实体，包含其他 Gambler；围绕目标移动以花瓣攻击。Super+ 才会腐化周围花朵，使其无法复活。Gambler 使用真实花瓣实体、对应花瓣生命、重装及特殊属性，不能用无碰撞装饰圆点替代。Clover 也有原生轨道实体，即使属于 passive petal 也应显示。

掉落资格仅按玩家归属的伤害贡献排名结算。Gambler 的身体、花瓣伤害及野怪反击不进入玩家排名；没有玩家达到现有贡献门槛时，不产生公共或私人掉落。玩家先造成合格伤害后，即使由 Gambler 或其他野怪补刀，仍沿用现有排名、掉落表、稀有度概率和倍率规则；Hel 禁止队伍扩展。`world_hel_behavior_test` 覆盖 Gambler 撞死、Gambler 身体 / Chip 打死野怪，以及零贡献、低于门槛、恰好达到门槛的组合。

沿用原生 `Chat/Gambler/Idle` 的十条环境台词；发送间隔 30–60 s 和听众范围 1800 为已有本地参数，wiki 只确认台词内容，未给出其节奏或范围。

录像的完整环及 owner/petal 同档检查结果（零稀有度不一致）：

| Rarity | Clover 46 | Dice 67 | Chip 75 | Card 76 | Domino 102 | 总数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Common | 1 | 1 | 1 | 1 | 1 | 5 |
| Unusual | 1 | 1 | 2 | 1 | 1 | 6 |
| Rare | 1 | 1 | 2 | 2 | 1 | 7 |
| Epic | 1 | 2 | 2 | 2 | 1 | 8 |
| Legendary | 1 | 2 | 2 | 2 | 2 | 9 |
| Mythic / Ultra | 1 | 2 | 3 | 2 | 2 | 10 |

Gambler 所属花瓣在 Common–Ultra 的实测半径固定为 Clover 10、Dice 14、Chip / Card / Domino 13；仅用于 NPC，未据此改写缺少玩家录像证据的全局花瓣碰撞半径。对应档位中，花瓣中心距离减去来源身体半径的中位数约 105–115 单位，支持身体半径加固定距离的 reach 模型，而非所有档位共用固定中心半径。

可用槽位序列为 Clover、Dice、Chip、Card、Domino、Chip、Card、Dice、Domino、Chip；此序列恢复的是各档 multiset，未独立测定圆周排列的绝对顺序。Super+ 沿用 wiki 最大十瓣规则。

Domino 的显示牌面由原客户端 `f2727` 根据实体 handle 选择：`tile = (((handle & 32767) ^ (handle >>> 15)) % 28)`，读取地址 `4542400 + tile` 的一个字节，低、高 nibble 分别为两侧点数。完整原生表为 `00 01 11 02 12 22 03 13 23 33 04 14 24 34 44 05 15 25 35 45 55 06 16 26 36 46 56 66`（十六进制），对应 `(0,0), (1,0), (1,1), (2,0), …, (6,6)`。服务端保留每瓣的 `domino_tile`，投影时分配匹配牌面的原生 handle，并以同档最高伤害乘两侧点数乘积再除以 36 计算伤害，保证所有观看者看到的点数与实际伤害一致。每次生成时在 28 面中均匀抽取仍属于本地随机分布选择。

原生 probe 的 `gambler-domino-native-handle-faces` 样例核对这 28 项原始内存表，并为全部 28 面构造原生实体，执行原 `drawEntity` 确认均输出 canvas commands；结果纳入 [npc-runtime-52618cae.json](npc-runtime-52618cae.json)。这只增加本地测试导出项，未改变原客户端的绘制代码或新增画面。

英文 Corruption 明确：由 Beetle Egg 召唤后变为 Hel Beetle 时，保留普通召唤 Beetle 的 HP / damage，增加传送能力；不能采用中文页冲突的 +50% HP 说法。已经召唤的 Beetle 在受腐化时即时转换，是对英文规则的本地解释，原文未区分触发时机。

本地参数：腐化半径 350、刷新持续 1 s、仇恨半径 700 / 逐档 1.3、response 10、strafe speed scale 1。具体环绕规律、相位、光环数值均未测定。

### Square

当前英文页规定其有 0.001%（1/100,000）概率替换任意 mob，因此包含 Hel。它永远被动、缓慢漂移并旋转，撞墙换向；Uranium、Honey、Light Bulb 不使其转为主动。Hel mobs 能攻击它。沿用现有全图替换与 Square 行为，录像未出现 Square，不能把其默认尺寸或速度算作 Hel 实测。

## Hel 玩家敌对关系

Hel 中不同账号始终互相敌对，包括同队玩家。花朵、轨道花瓣、飞行弹幕和召唤物共用这一关系；普通接触仅结算一次双向交换，花瓣继续使用既有耐久度和 multihit 规则。追踪弹、Lightning / Battery 链、Laser、Web / Electric Web、Pollen 和花瓣吸附同样可选择敌方玩家及其可攻击实体，排除自己的花朵、花瓣和召唤物。空间查询仍共用现有 broad phase。

Relic 不跨敌方玩家分享伤害或光环；Monstera 和 Shell 不向敌方提供治疗或护盾。Fang 可从对敌方花朵造成的实际伤害中回血；Salt 按当前英文页对花朵反射 20% 伤害，投射物伤害反射回其所属花朵，并阻止反射递归。其他地图保持原有友方规则。

`world_hel_pvp_test` 覆盖同队玩家单次双向身体接触、花瓣耐久交换、玩家与花瓣的自身免疫、弹幕 / 追踪 / Lightning / Laser / Web、召唤物、Relic、Fang、Salt，以及 Garden 对照。

## Hel 排行榜与 Squad 禁止

按用户指定，排行榜累计当前 Hel 生命获得的打怪 XP。与掉落共用伤害门槛及贡献排名：普通档前四名且至少 5%，Super / Unique 前十五名且至少 1%，Eternal 所有至少 1% 的玩家。每个合格者获得该怪的完整目录 XP；不受实际随机掉落是否命中、Bonus 或掉落倍率影响。野怪补刀不影响已经达标的玩家，野怪伤害不进入玩家排名。Hel 在世界结算层也禁止队伍分享，即使仍有旧队伍缓存也不能扩展奖励对象。

榜单显示同一 Hel 实例的前九名存活玩家及自己，同分按 AccountId 稳定排序。死亡清零，重新开始为零；短暂断线仍保留活体时保留分数。已死贡献者照常获得账号 XP，但不恢复已结束生命的榜分。分数在击败结算时累加一次，数据库失败重试不重复加分，也不会污染重生后的分数。正常转图结束本趟分数，转图失败回滚至原实例保留分数。此次未扩展击杀玩家抢分或死亡 Basic 奖励。

沿用原 client 的 component 18 排行榜，field 16 记录个人分数，fields 63 / 65 / 66 / 68 / 69 对应身份、分数、行数、存活人数和名字。没有增加客户端界面。服务端以饱和 uint64 精确累计和排序，原生榜单的 u32 显示上限为 4,294,967,295；个人辅助 f32 字段另防止上限舍入成 2^32 后被原客户端显示为零。未进入前九时直接发送自己的第十行，避免个人行依赖 f32 的精度。

每个共享冻结发布快照仅扫描一次玩家 registry、保留九名；每位观看者只处理最多十行，变化时才发送。远处榜首使用稳定身份别名，不把其实体、花瓣或附近怪物加入 AOI；别名经原有删除 ACK 回收。原生 reader 执行证据及 HUD 静态消费链见 [hel-scoreboard-52618cae.json](hel-scoreboard-52618cae.json)。

Hel 拒绝建立、邀请、接受和自动匹配 Squad；已有成员进入后退出队伍并删除原生队伍组件。尚未入队者的待处理邀请也在进入时失效，返回其他地图不能再接受旧邀请。`world_social_session` 验证全部入口及转图清理；`world_hel_scoreboard` 验证贡献资格、排名上限、完整 XP、断线 / 死亡 / 重生、结算重试、冻结快照及别名回收。

## Plinko 下注与结算

Hel 游戏中及原生主页均可使用未装备的 Common–Super Chip 下注。每次接受扣除一枚 Chip，按原客户端十七个桶的倍率返还同档 Chip；1 倍包含本金，0 倍也属于成功接受的下注。扣款、奖励和 profile 版本在同一事务提交；同一可靠请求的重传复用现有 OperationCache 中的路径与结果，不重复扣款。新客户端文档重置 roll ID 后可正常下注，被替换的旧文档失去操作权限。

请求使用原生 command 12，结果使用 command 61；结果先于权威 profile 发送，由原客户端管理并行弹珠和动画期间的待入账奖金，不新增画面。`world_plinko_wire` / `world_plinko_store` / `world_plinko_session` 覆盖概率桶、余额、事务回滚、重传、并发、地图权限及重连；`world_plinko_native_protocol` 使用 C++ writer fixtures 执行原客户端发送、结果和 profile 消费函数。完整规则、原生证据及动画验证边界见 [plinko.md](plinko.md) 和 [plinko-runtime-52618cae.json](plinko-runtime-52618cae.json)。

## Mark、禁足持久化与原生主页

运行时沿用空间索引进行目标、光环与接触筛选。Gambler 装备最多十瓣；牙齿导弹固定五个挂点；massive 链受实体上限限制。Hel 随机出生的最多 256 次候选检测共用一次局部 broad phase，避免每个候选重新扫描整张地图。

Mark id 61，接近死亡花朵后附着并开始激活；自身无接触伤害。激活毫秒为 `[960000,480000,240000,120000,60000,30000,10000,4000,2000,2000]`，重装 1000 ms。Common–Super 禁足 300 s；Eternal / Unique 禁足 3600 s。再次被 Mark（包括已在 Hel）会随机重生在 Hel 并重置期限。复活、目标换生、其他 Mark 先完成、目标离开等失效情况须取消旧附着。

成功传送同步持久化 Hel 首次发现 / 主页入口和绝对禁足截止时间，刷新、断线、服务端重启不能提前解除。截止前只允许 Hel；到期按既有访问权限恢复其他地图。原生主页使用客户端已有地图权限与禁足显示逻辑，不新增客户端画面。原生 projectile 9/10 的绘制也通过原客户端功能性 harness 与 C++ writer fixture 验证，见下方同一运行时证据文件。

[npc-runtime-52618cae.json](npc-runtime-52618cae.json) 的功能性原客户端 harness 验证：Hel resource kind 为 **16**（f802）；当前 profile reader f2545 的可选 tag **13** 读取 f64 Unix 截止时间；f2007 在截止前仅允许 Hel，精确截止时刻恢复所有已访问地图，清除禁足不会清除 Garden / Hel 访问权限。map kind 16 是当前原客户端运行时探测结论，不是本次录像直接解出的 map pair。

## 复现与验证

```sh
python3 -m tools.recording.audit.hel_mobs --export --prefix /tmp/hel
python3 -m tools.catalog.hel_report
python3 tools/catalog/generate.py --check --self-test
python3 tools/behaviors/merge.py --check
python3 -m tools.catalog.hel_report --check
python3 -m unittest discover -s tests/recording -p 'hel_mobs_test.py'
python3 -m unittest discover -s tests/recording -p 'factory_wire_test.py'
```

审计回归检查稀有度继承、tooltip 整体替换、缺失 body 来源、毒 / 导弹 / Mark 参数、挂点角度、原生 projectile 9/10、十节链分组以及各档 Gambler 完整花瓣组成。原生行为测试目标为 `world_hel_behavior_test`，Mark 模拟为 `world_mark_test`，路由 / 禁足 / 重启持久化为 `world_hel_route_test`。

当前 CTest 包含 Hel 行为、PvP、Mark / 路由、Plinko、Hel 排行榜与原 Wasm 读取验证，共 67 项；单元 / HTTP 套件共 98 项。容量用例填满 819,200 个实体槽位，使用串行调度避免与其他完整世界用例争用内存。Hel 录像审计回归 **4/4**、Plinko 录像命令解析 **2/2**，以及目录 / 行为 / 参数生成一致性检查均通过。最终整套执行结果见本次任务的验证回执。

NPC 原客户端功能性 harness 使用最终 C++ writer fixtures，包含 Beetle 瞬移；Plinko 验证覆盖四次并发下注及对应结果 / profile 更新。Hel 榜单 reader 验证全十行、Unicode / 长名字、数值边界、更新清空和删除。这些原生功能测试均已接入 CTest。HUD 绘制本身未包含在新增榜单 reader probe 的执行范围，榜单与原 UI 的关联由静态消费者确认。

另外执行过的通用录像工具套件仍暴露两处既有 CLI 导入问题：`super_shooters.py` 直接运行找不到 `tools` 包，`super_shooter_warnings.py` 在导入时解析必填命令行参数。它们未在此次 Hel 改动中修改；上述定向录像测试不依赖这两个入口。
