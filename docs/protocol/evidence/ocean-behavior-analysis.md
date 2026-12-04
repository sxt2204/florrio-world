# Ocean 录像：行为与参数取证

本报告仅覆盖 `data/local/recording/Ocean`，不将 Ocean-2/Jungle 的观察混入本录像的实测值。原事件 SHA-256、完整 handle、epoch/tick、sequence、实体字节片段、局部时钟和各样本坐标保存在 [ocean-only-behavior-observations.json](ocean-only-behavior-observations.json)。使用历史客户端 build `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`；当前重建客户端的 2026-12-04 build 不应反过来用于解码历史录像。

## 观察范围与方法

实际抽帧检查了全部 10 个 canvas 分段，每段取四个时点。约 0–24 秒是 Garden/切图前场景，25–35 秒为 Ocean 连接过程，36–105 秒经过低稀有度海域，106–182 秒穿过长有植被的走廊，182–244 秒主要为 Legendary/Mythic 海域，约 246 秒原客户端显示被 Jellyfish 击杀。视频确认了 Shell 的停顿与瞬时跳移、Crab 的横向绕行和长直线冲刺、Starfish 受击后缩肢回退与回满后重新追赶、Leech 长条体的快速追赶和 Jellyfish 的缓慢接近。抽帧只能确认这些可见阶段，不能从稀疏截图恢复每次攻击的精确时点。

WebSocket 则顺序解码 6,036 个 world snapshot。known full record 确立物种/稀有度/所有者，之后只搜索这些完整 handle 的 sparse 更新。位置和生命值前缀可读而后续字段未知的记录仍标为候选，不能当完整世界重放。并行 socket 可乱序到达，按 epoch/tick 组织轨迹；同 tick 的 packet wallTime 取中位数，再在所测窗口附近 ±100 tick 做线性回归。速度统计采用连续 10 tick、没有观察到生命值或已知状态变化的窗口，不以固定 25 Hz/30 Hz 乘位移。分布中的速度带是观察到的运动模式，不自动等同于已经证明其因果的 AI 状态。

另一个容易误判的地方是 sparse field 86：它可观察到 `0`、`1`、Starfish 的 `3`，但另一次 full arrival 的未解释尾部也可能重设状态。不能跨该 full 无限延续旧的 86 值。本报告的关键防御周期均没有中间 full。

## 物种与碰撞几何

Ocean 主体出现 Bubble、Shell、Starfish、Crab、Jellyfish、Sponge、Leech。开头另外识别到 Rock、Ladybug、Bee、Baby/Worker Ant、Centipede/head/body；尾部识别到 Dandelion、Oracle。前场的 Garden 物种参考已有 [Garden/Ant Hell 行为审计](../garden-ant-hell-mob-behaviors.md)，不能因为本录像命名 Ocean 就将其删除。

下表是 wire radius，代表协议几何，不能当作 SVG 外接框大小。小数尾差保存在 JSON。

| Mob | 本录像实际稀有度 | 实测半径 | 可采用的基准与边界 |
| --- | --- | --- | --- |
| Bubble | Common–Legendary | Common 50.262–74.978；Unusual 60.252–89.708；Rare 80.383–111.613；Epic 119.229–142.024；Legendary 156.660–219.337 | 同稀有度每个实体不同；支持 Common 约 50–75 的随机大小，再乘稀有度倍率，不能固定 30 |
| Shell | Common–Legendary | 40、48、60、76、120 | Common 40；本录像支持 1/1.2/1.5/1.9/3 倍率 |
| Starfish | Unusual–Mythic | 38.4、48、60.8、96、160 | Common 32 由这些倍率回推，Common 本身未录到 |
| Crab | Common–Legendary | 35、42、52.5、66.5、105 | Common 35，命中区域可大于画面主体，符合有效 wiki 的提示 |
| Jellyfish | Common/Unusual/Rare/Legendary/Mythic | 50、60、75、150、250 | Common 50；Epic 本录像未识别到 |
| Sponge | Common–Legendary | Common 50.285–74.092；同档持续有尺寸差异 | 亦为随机尺寸；颜色差异与 wiki 一致；不能用统一固定半径 |
| Leech head | Common–Legendary | 10、12、15、19、30 | Common 10；扫描器未完整枚举全部身体记录，不能宣称身体不存在或节数已恢复 |

原客户端导出的 catalog 对 HP、伤害、护甲等有更强的静态证据；应保持这些导出值，不用录像中的量化血条重新猜总 HP。半径则是服务器发来的实测几何，足以修正 catalog 中尚属本地假设的统一 `30`。

## 移动与攻击

速度单位为地图坐标/秒。下列中位数均保留了选择条件、样本数及局部时钟；它们适合校准，不是官方源码常量。

| Mob/阶段 | 观察 | 可复核窗口或参数 | 置信度与实现含义 |
| --- | --- | --- | --- |
| Bubble 漂移 | 极慢、持续漂移，受碰撞可额外移动 | 161 个 handle 的所选慢速窗口中位数 12.480；P10–P90 11.989–12.798。例 `0x185434f3`、seq 9824→9872、tick 46200108→118、局部 39.800 ms/tick | 高：约 12.5 的慢漂移；不能当静止或主动追击 |
| Sponge | 主体静止，少量亚像素位移及被碰撞后的衰减 | 所选低速窗口中位约 1.04；另有外力峰值 | 高：没有自主追击；不能把外力位移误拟合成 wanderSpeed=1 |
| Jellyfish 闲游/追击 | 闲游曲线运动，上包络约 85–88；追击较直，约 125 | 追击速度带的 20 个 handle 中位 123.441；P10–P90 117.608–129.225。例 Legendary `0x09ea3fd3`、seq 26827→26883、tick 46203354→364 | 高：追击约 125；闲游的单一目标速度没有完整恢复 |
| Leech 闲游/追击 | 闲游仍明显快于多数海洋怪，激怒后极快追赶 | 闲游速度带中位 247.638；追击 14 个 handle 中位 626.058、P10–P90 598.306–639.288。例 `0x18a0b6b5` seq 7359→7419、tick 46199661→671 | 高：约 250 / 625 的两个模式；贴附后的每秒吸血值优先用 catalog，录像未独立恢复 tick 间隔 |
| Starfish 追击 | 全速持续追赶 | 17 个 handle 中位 311.687；P10–P90 301.293–320.515。Mythic `0x196689ea` seq 25779→25830、tick 46203160→170 | 高：约 312.5；不是所有移动阶段都应用该速度 |
| Starfish 防御 | 回退、治疗，回满后才重新追赶 | Legendary `0x19061eed` 防御后段约 123，Mythic 其他段约 131；推挤仍可能混入 | 中高：约 125 的回退速度；进入状态后须锁存至满血或治疗被充分压制 |
| Crab 闲游/环绕 | 闲游慢，战斗中绕行明显更快 | 闲游上包络约 87.5；环绕/接近速度带中位 333.663、P10–P90 309.794–369.089 | 中：环绕约 350 为合理本地近似；径向修正使实际速度变化，不是固定圆轨迹 |
| Crab 冲刺 | 明显加速后沿近直线快速移动，再下降 | 4 个 handle 的所选冲刺窗口中位 823.803。Epic `0x19240661` seq 27151→27204，tick 46203412→422，331.95 单位/10 tick，40.369 ms/tick；同次连续 >600 的段约 35 tick/1.41 s | 高：冲刺约 825–850；完整预备/冲刺周期仍未充分恢复，不能将阈值段 1.41 s 直接命名为官方 dashDuration |
| Shell 冲刺 | 脉冲跳移后速度迅速衰减，随后近乎静止 | Legendary `0x18dfa0db` 观测 burst tick 46202918、2961、3004，间隔两次均为 43 tick，约 1.76–1.84 s；后两次首步位移约 121.58、120.07，初速约 2.85k；后继单步位移比中位约 0.72 | 中高：约 1.8 s 重复的冲量；`3000` 初速与 `exp(log(.72)*dt/.04)` 衰减只能标本地拟合，碰撞可能混入；不能以 0.65 s 恒定高速段代替 |

### Starfish 的关键状态机证据

Mythic `0x196689ea`：tick **46202950** 的 HP byte 为 **126**（约 49.4%）；tick **46202951** 为 **129** 且 field 86=**3**。因此第一次观察到状态 3 时血条已经略高于 50%，符合“上一步受伤跌破阈值，下一步开始治疗”的顺序。它没有在回到 50% 时退出，而是一直治疗，tick **46202990** 达 **255**，tick **46202991** 才 field 86=**1**。第二轮也由低血状态持续到满血。

独立的 Legendary `0x19061eed`：tick **46203664** HP=**69**、state=**3**，直到 **46203721** HP=**255**，**46203722** state=**1**。这两组足以否定每个 tick 仅以 `hp < 0.5` 决定是否逃跑的实现。视频对应 `665b1654-782d-42f8-b71b-c21d8a7a79e4.webm` 的约 1.36 秒起，以及末分段 `8b1fe9b2-038b-4838-89fd-0a1b881c15c1.webm` 开头附近。

有效英文 [Starfish wiki](../../../reference/wiki/en/mobs/Starfish_(Mob).md) 给治疗 **40% max HP/s**。本录像量化条的几个单调治疗段，按局部 packet clock 拟合约 **0.31–0.35 max HP/s**。尚未排除未解释 debuff、血条同步细节及连接延迟，因此应同时保留“wiki 0.4”和“本录像条速约 0.31–0.35”的差异，不能把 0.4 宣称为本录像精确恢复值，也不能直接拿不完整 debuff 状态覆盖权威机制。治疗被足够 Dandelion debuff 完全压制时，wiki 另说明不再保持防御。

### 警戒距离：条件区间，尚不是已恢复的公式

以下均配对同一 epoch/tick 的 mob 和主花中心，列第一条 field86=1 前后的中心距。范围并未加减半径。前后 tick 的位置在 JSON 中各有独立 sequence，不能按事件到达先后来排序。

| Mob | 观测的启动区间 | 定位 | 使用边界 |
| --- | --- | --- | --- |
| Unusual Jellyfish | 801.4 → 791.3 | `0x18e233b2`，tick 46200938→939，seq 14331→14338；此前确有 state0 | 约 800 有较强几何支持；仍是本地校准 |
| Unusual Crab | 780.1 → 742.2；另一只 753.4 → 719.3 | `0x19261874`，tick 46199948→949；`0x197689c3`，46199856→857 | 约 750 的候选，索敌更新相位和高速经过影响区间 |
| Rare Crab | 973.3 → 944.5 | `0x19728785`，tick 46200381→382 | 支持接近 950 的候选，不足以外推所有稀有度公式 |
| Rare Jellyfish | 997.4 → 984.7 | `0x1905012a`，tick 46199962→963 | 另一些 Rare 在更近处才切状态，可能是重新索敌/外力/激怒，不能只挑一条当固定常量 |
| Unusual Leech | 1188.7 → 1163.1 | `0x0992beee`，tick 46200063→064 | 明显大于同档 Crab 的候选范围；其他只在约 1,090–1,255 开始追击 |
| Legendary Leech | 启动记录中心距约 1,838 / 2,082 | `0x18f32c96` / `0x18e53345` | 只有启动点；其中一只开始时距离还在增加，不能据此给闭区间 |
| Starfish | Rare 初次/再次启动约 825–947；部分起动更近 | `0x1944275b` / `0x18df2c06` / `0x191197a0` 等 | 主花高速 Bubble、远距 Wing/Lightning、再索敌等影响未完全排除，本录像不独立给精确警戒公式 |

这些值仅对本录像的装备与附近友军条件成立。主动怪可被 petal 提前激怒，检测有更新相位，主花每 tick 可移动很远，不能将首次追击的中心距单点视为精确检测半径。Shell 为中立：被激怒时距主花约 1,049.5 的记录，不是自动警戒半径样本。

### 攻击机制与 wiki 校准

- **Bubble**：有效 [wiki](../../../reference/wiki/en/mobs/Bubble_(Mob).md) 明确始终被动、免疫 poison/lightning、物理高甲、死亡向周围花和怪施力。录像支持缓慢漂移及大小随机；死亡推力的半径/初速、Super 释放低档 Bubble 的周期均未单独测出，不能用录像名义补数。
- **Shell**：有效 [wiki](../../../reference/wiki/en/mobs/Shell_(Mob).md) 明确中立、护盾初始等于本体 HP、激怒后持续追源直到目标死亡、普通档在地面留下 Pearl；Super 才向目标发射并回收 Pearl。本录像未建立 Pearl 的完整实体轨迹，也未建立 Super，因此不能声称普通 Pearl 的周期、存活期、Super 回收周期已恢复。wiki 写“满血且未受伤时回盾”；若 Ocean-2 在非满血时出现回盾，应在汇总报告将其作为**历史录像事实与 wiki 描述差异**保留，不可修改掉原证据或把 wiki 条件当实测。
- **Starfish**：阈值为半血，防御状态具有锁存；恢复到满血再追击。治疗 0.4/s 是 wiki 数值；可见四肢收缩由客户端原有显示逻辑处理，不新增画面。
- **Crab**：有效 [wiki](../../../reference/wiki/en/mobs/Crab.md) 支持围目标保持距离、左右换向、按面朝方向的快速冲刺。录像支持多阶段运动，未给完整周期与固定环绕半径。不能用每只主动怪的通用直线追击替代。
- **Jellyfish**：原客户端 catalog 的 Common `damage_lightning=25`、`lightning=7`、`bounces=2` 是**接触电伤**和**独立连锁电击**两组属性；`derived.damage` 没有值，不能据此令接触伤害为零。有效 [wiki](../../../reference/wiki/en/mobs/Jellyfish.md) 明确接触电伤绕过 Armor/Evasion、可由 Rubber 吸收，慢慢接近后保持距离，连锁瞬发且不落空。Super 无伤害的禁用花瓣冲击波本录像未建立。约 246 秒的原客户端死亡面板确认为 Jellyfish，但并不单凭面板区分致死的是接触还是连锁。
- **Sponge**：有效 [wiki](../../../reference/wiki/en/mobs/Sponge_(Mob).md) 明确永远被动、无自主移动、颜色尺寸同档可变。录像中的少量位置变化应作为外力/约束/数值抖动处理。
- **Leech**：有效 [wiki](../../../reference/wiki/en/mobs/Leech.md) 明确头靠近后附着、定时 lifesteal，身体和头共用 HP、身体受花碰撞的击退较小，任一节状态影响头。身体应共享血池而非 Centipede 式分血。本录像尚未完整恢复节数、精确吸附距离/相对位置、可否甩脱和吸血周期；catalog 的 lifesteal 值不可直接当每帧伤害。

## 主玩家 petal 与可确定的作用

Ocean 主玩家 handle 为 **425528056 / 0x195d0af8**。其 known-full 身体只建立下列 **11 种** petal。录像总 inventory 还含 Stinger、Faster、Heavy、Web、Corn、Yucca、Uranium、Clover、Powder、Lotus、Cotton、Root、Glass、Magic Leaf、Golden Leaf、Dust 等，属于其他 owner/前场；不能据此声称主花装备过它们。没有可识别身体的被动装备亦不能据扫描器缺席断言不存在。

| Petal | 主花观察范围/几何 | 有效 wiki 与客户端属性校准 | 未实测部分 |
| --- | --- | --- | --- |
| Mythic Light | 220 个不同 handle，33.073–243.941 s，radius7 | 每 slot Mythic+ 为5份，各自接触/承伤；wiki reload0.8s。属于同 slot 的多份，不能把5份统计成5个装备slot | 本录像未独立恢复每次碰撞冷却 |
| Ultra Wing | 11 个不同 handle，33.673–243.829 s，radius15 | 攻击时周期外伸返回、自旋，拥有比通常轨道远的接触距离 | 幅度、周期及精确弹簧公式未由本录像拟合 |
| Mythic Bubble | 348 个不同 handle，36.705–182.400 s，radius12 | **defend** 时消耗并沿 Bubble 反方向推主花；相邻叠加、对侧可抵消。视频高速旅行与频繁生成/消耗一致 | 348 是独立 handle 数，不是348次按键；速度/冲量尚不能仅据总次数恢复 |
| Mythic Yin Yang | 42 个不同 handle，37.073–182.571 s，radius12 | 奇数/偶数改变公转方向、每两枚改变列层布局；取决于装备而非是否正在碰撞 | 多次 full 不等于42枚同时装备；本录像不独立恢复分列算法 |
| Ultra Leaf | 48 个不同 handle，33.394–208.535 s，radius10 | 按秒持续治疗主人；目前 wiki 明确不再治疗友方 mob，具体 healing 读原 catalog | 是否完全受花瓣损坏/重生阶段影响应由已建立的单独机制证据决定 |
| Mythic Sand | 88 个不同 handle，33.238–244.167 s，radius5 | 同 slot 4粒方阵、各自 damage/health，Duplicator 增粒；不是 Light 的分散轨道 | 各粒对同目标同时命中的判定次序未独立测出 |
| Mythic Magnet | 3 个不同 handle，36.911–208.324 s，radius16 | 存活时拾取范围加成，不同 rarity 按 catalog；自身不叠加，可与 talent 相加；攻击时不向外伸展 | 本录像不独立给坐标单位的吸取运动公式 |
| Ultra Lightning | 8 个不同 handle，33.508–209.178 s，radius20 | 接触花/mob/Assembler 才启动并自毁，连锁次数读 catalog；绕过护甲/闪避、瞬时停速。对无生命投射物不能按普通实体输出电伤 | 搜索半径、同血池多节是否每节都能吃一次链、暂止时长需独立证据 |
| Ultra Orange | 47 个不同 handle，33.776–244.718 s，radius12 | 同 slot三部分，自转且两份较外；defend 时不参与碰撞。不能将其当3个相互独立的slot | 47不是同时份数；精确中心偏移/自转频率未由本录像恢复 |
| Ultra Bone | 5 个不同 handle，33.508–229.992 s，radius14 | Armor 属性按原 catalog；每次承受物理命中后剩余甲减半；电伤绕过甲 | 不能仅据它存在就声称主花抗 Jellyfish；本录像未逐击测甲量 |
| Ultra Coin | 10 个不同 handle，33.508–243.829 s，radius13 | 普通接触 petal，wiki 相比同档 Basic伤害+50%，无主动技能；不应生成额外金币/远程投射 | 本录像未做独立定量DPS对比 |

这些机制的 en wiki 路径均为 `reference/wiki/en/petals/<Name>.md`（Yin Yang 为 `Yin_Yang.md`）。当前行为 JSON 已有大量正确机制叙述，但其中若干 params 是旧的本地近似；“JSON 写过”不等于原录像已验证。尤其 Bubble 的 `propel=460`、Wing/Orange 轨道幅度和 Lightning 搜索距离，须与可复核的单独物理证据区分。

## 供实现与回归使用的结论

优先修正帧直接建立的半径、Bubble/Sponge 随机尺寸、海洋各 mob 的速度层次、Shell 脉冲式移动、Starfish 防御锁存/慢回退、Jellyfish 两种电伤来源及 stand-off、Shell 激怒后的目标存续、Leech 共享血池/状态传播。现有原客户端渲染足以表达这些状态，应通过已有协议字段和原 native effect 接入。

最小回归夹具可从 JSON 取三组原记录：Starfish `126 → 129/state3 → 255 → state1`，Shell 连续43tick间隔的两个 burst，Jellyfish 的同 tick 花/怪中心距 `801.4 → 791.3`。夹具应核对真实字节和状态机意义，数值校准测试允许已声明的局部拟合误差；不要编造未观察到的 Super、脱战秒数、Pearl 周期或普适警戒公式。
