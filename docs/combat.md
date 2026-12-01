# W2 基础战斗与提交顺序

本章对应 G4/W2.5–6。`server/world/world_instance.*` 处理权威模拟，wire 层只消费视图与有界事件。实体身份与显示数值来自 [当前内容目录](catalog.md)：118 花瓣 / 83 怪物 ID；行为族与 AI 仍按本文的 LOCAL-CHOICE 边界执行。当前 build 仍为冻结的 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。本文所有战斗数字、时序、奖励和竞争规则均为 **LOCAL-CHOICE**；目录 tooltip 只证明显示数字，官方服务端算法仍 UNKNOWN。参数逐项登记在 `data/catalog/catalog.json#localSimulation` 与 `data/rules/rules.json`，不得将本地浏览器通过写成官方战斗校准通过。

## 暂定 tick 相位

1. 处理 join/leave/expiry、开发 fixture、死亡/重生队列。网络回调只排队；世界修改在 `step(dt)` 内。
2. 消费每连接最新输入，验证 controller、sequence、LifeId 与地图；移动经真实 Garden 碰撞解析。
3. 按固定角速度更新花瓣相位，跟随移动后的本体；攻击半径 110、通常 65、防御 35。花瓣使用 legacy 径向弹簧与阻尼追赶移动目标，而不是直接写入轨道点；两键同时按下时防御半径优先。Rose/Missile 触发互不共享计时器。
4. 低级怪选择范围内最近活体并移动；Rock 静止。Missile 按发射时 aimAngle 前进，墙碰撞与寿命独立终止弹体。
5. 分离重叠玩家；重建 QuadTree broad phase。精确检测使用圆形及相对运动的 swept circle，空间索引只提供候选。
6. 生成接触记录与 HealthChange；按目标 EntityId、攻击者 EntityId 稳定排序后应用伤害/治疗。每个模拟 tick 都重新结算持续重叠，不维护碰撞冷却。碰撞响应按半径平方分离双方并施加独立衰减冲量；伤害、治疗、击退、归属与显示各是独立步骤。
7. 汇总后生命值为零才结算一次死亡。花瓣破损进入独立槽冷却；怪物贡献、死亡、掉落分别记事件；玩家阵亡保留 health=0 的尸体至 Continue/重生。
8. 活体进入拾取半径后调用同步持久提交函数；只有成功返回后删除掉落并发 pickup。失败保留掉落，500 ms 后重试。
9. 更新空间索引，发布视图/事件。多个 simulation tick 可以合并到一次 publish，单调事件序号不因快照重发而回退。

这份顺序是可替换的本地实现，并非从官方服务器采集得到的顺序。

## 花瓣、弹体与生命

账号首次登录时持久化赠送 5 Common Basic 和 1 Common Rose，默认活动槽装备 5 Common Basic，Rose 保留在库存。首次进入及新生命恢复这五个默认活动花瓣，重连、重生不会重复赠送库存；不再使用 Basic/Rose/Missile 三槽占位。每个槽保留 owner LifeId、相位、激活时长、回充余量与当前 EntityId。破损时删除当前碰撞实体；2.5/3.5/1.5 秒回充后分配新代际实体，旧 wire 映射不会成为新的碰撞身份。暂停、死亡、离开与重连不靠每 tick 随机造花瓣实现。

Basic 接触伤害 10、生命 10。Rose 接触伤害/生命均 5；主人受伤且未按攻击，激活计时达到 1.5 秒后治疗 7.5（钳至 maxHealth）、破损并开始 3.5 秒回充。Missile 攻击激活 0.5 秒后生成独立弹体，朝当前 aimAngle 以 500 units/s 飞行，首个精确命中结算 35 伤害后消失，未命中时最多存活 1.8 秒。弹体与发射槽的回充状态分离。

玩家与同一怪物的本体、花瓣是不同接触对，允许同 tick 都命中。持续重叠在每个模拟 tick 都结算，不设碰撞冷却；本轮没有分节共伤、护甲/debuff 或 PvP，相关官方规则继续 UNKNOWN。玩家接触伤害是本地 5，低级怪伤害 10，接触响应按半径平方分摊双方的分离量和衰减冲量，冲量的基准总位移为 18；所有击退通过 `GardenMap::resolve_move`，不会绕过墙/边界碰撞。

阵亡立即撤销输入效果，清除所属花瓣、回充槽与弹体。尸体为非 alive、health=0，不再碰撞/拾取/治疗；重生分配新 LifeId、EntityId 与控制票据，并给 2 秒本地保护，防止出生点残留接触立即再次阵亡；保护事件不产生伤害，击退仍经地图解析。旧生命输入仍被拒绝。断线保留同一生命和世界体，重连仅重绑控制。正式运行会在出生区域放置一只 Rock 和远处 Ladybug/Baby Ant，能通过同一模拟发生战斗；W2 不创建 Wave 波次，持续生态和地图 spawn budget 在 W3。

## 因果事件与经济边界

`WorldEvent` 保留 `sequence/tick/type/entity/life/position/value/cause/attacker/owner/attacker_life/health_after`。HealthChange 的 value 是实际应用的有符号变化，过量伤害不会被重复记成贡献。死亡只读一次已经汇总的权威生命值；后续快照、发布和重连都不再次执行模拟伤害。

事件日志保留最近 2048 条，序号永不回退。日志淘汰不会撤销已提交结果；消费方若落后于保留边界，必须从当前全量状态恢复，不能把旧事件重新作为攻击或交易命令。客户端表现事件与数据库操作有不同的幂等边界。

每只怪物单独按有效伤害登记贡献，最高贡献者（同分取较小 AccountId）记录为奖励归属。W2 明确选择：每只死亡怪物产生 1 个 type=1/rarity=1 Basic，掉落公开，最先成功提交者取得；同 tick 多人竞争按 AccountId 排序。Basic 0 档在冻结导出中不可掉落，因此不把它用作 W2 掉落。概率、分享和归属规则全部是本地选择。

`set_pickup_handler(bool(AccountId,const DroppedItem&))` 是唯一入库边界。每个掉落带 `key/type/rarity/count`；宿主必须在首个掉落前调用 `set_drop_epoch`，为每次启动分配新的持久唯一命名空间，key 为 `epoch:world:drop:sequence`。默认 replay epoch 只供确定性原生测试，不能让不同宿主重启共用。handler 先完成 SQLite 唯一 claim、operation、库存和 outbox 的 COMMIT，再返回 true。世界不会在失败/异常时删除掉落或提前播放 pickup。

## 开发场景和原生验收

`enqueue_fixture(name)` 只由开发宿主路由暴露，在下一 tick 应用；正式宿主仍用同一模拟路径。`default` 保留 G2 静止显示夹具；`empty` 清怪，`arena` 给静止/追击怪，`target` 在出生点东 150 放 20 HP Rock（通常半径够不到、攻击半径能碰），`death` 在玩家旁放高生命/200 接触伤害 Rock，由正常精确碰撞致死，`drop` 在出生点东 180 放一个可争夺掉落，`orbit` 在出生点东 120 放一只 500HP、零接触伤害的 Rock 供花瓣窄相碰撞观察（Missile 不会提前击杀目标），`wall` 在真实北侧水边设置接触击退场景。切换场景不会创建另一套伤害或拾取实现。

`tests/native/combat_test.cpp` 验证同时本体/花瓣命中、完整 cause 链、唯一死亡/掉落、回充新代际、Rose 治疗、Missile 首撞/寿命、提交失败及两人竞争、连续接触、双方持续击退、真实墙击退、正常战斗阵亡与旧生命拒绝、追击、确定性摘要及日志淘汰。旧 `world_test.cpp` 的 G2/G3 控制/地图契约保持通过。浏览器 `W2-01`/`W2-02` 验证双人同图与攻防，`W2-03` 验证墙/角落/花瓣窄相碰撞，`W2-04` 验证正常战斗阵亡与原 Continue，`W2-05` 验证掉落争抢/重连/重启，`W2-08` 验证手动/实时时钟与正式宿主无开发路由；原始画面、实际 socket 与持久化放行证据由 G5 报告提供，原生测试不能代替它们。
