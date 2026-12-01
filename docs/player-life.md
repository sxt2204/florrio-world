# 玩家控制与生命状态机（G3）

本文件是 `server/sim/player_input.hpp`、`server/sim/player_session.*` 与 `server/world/world_instance.*` 的契约。所有网络回调只入队；`WorldInstance::step(dt)` 在 tick 边界统一改变权威状态。

## 1. 状态转换

```text
        join(account, connection, spawn)
none ─────────────────────────────────► alive
  ▲                                      │  kill(life)
  │                                      ▼
  │                                   dead
  │                                      │  respawn(controller, old life)
  │                                      └────► alive (new LifeId + new EntityId)
  │
  ├── expire(account) / voluntary leave ──► departed
  └── disconnected ──► alive (no controller; reconnect reattach, same LifeId/body)
```

- `join` 首次创建 `LifeId` 与 `EntityId`；同一账号的第二个连接只重绑控制票据，不创建第二个身体。
- `reattach`/新物理连接只改控制票据；`LifeId`、`EntityId` 和位置保留。
- `kill` 只把身体标为非 alive，停止攻击/防御并记录死亡；旧输入仍以 `dead` 拒绝。
- `respawn` 先删除旧尸体，再分配**新 LifeId**、新代际身体与新控制票据；旧 `LifeId` 的输入为 stale。
- `disconnected` 释放控制但保留身体，允许重连；`voluntary`/`expired` 删除身体并进入 departed。
- 原版 Abandon game 发送空请求16：删除当前生命及所属花瓣/弹体，清除客户端的实体投影与 follow，再以 view flag4 回到 Ready。region/view、epoch 与可靠请求序号保留；再次 Ready 创建新生命及 wire 代际。Continue 的91之后附带的16只做 UI 清理，可跨物理帧，不能取消重生。

## 2. command 65 输入

当前原版命令 65 的字段边界为 14 字节：

```text
u8 buttons, f32 angle, f32 distance, u8 field3, f32 zoom
```

- `angle` / `distance` 是**从玩家指向鼠标世界点的相对极坐标**：方向为 `(cos(angle), sin(angle))`，距离为 `distance`（模拟单位）。原件 `f1937` 用 `distance / 100` 缩放预测速度；服务端当前取 `min(maxSpeed * dt, distance)`，最大速度是 LOCAL-CHOICE `220 units/s`。
- `distance <= movement.inputTargetStop (0.001)` 是显式停止，不移动。
- `buttons` 的 bit0/bit1 被本地映射为 attack/defend（`input.attackBit=1`、`input.defendBit=2`）；bit2 是每次都出现的 baseline。原版真实鼠标输入验证左键对应 attack，右键对应 defend；官方速度/半径仍为 LOCAL-CHOICE。
- `field3`、`zoom` 保留但当前不改世界状态。
- 玩家身体投影始终使用角度0，脸部保持直立；模拟朝向通过独立瞳孔方向字段发送，attack/defend 通过独立表情字段发送。停止移动时也会同步按键变化，其他玩家能看到同样的表情。花瓣/弹体保留各自旋转。新玩家 health 满、shield 为0，后续 health 更新不增加 shield。
- `f1938` 每1231个渲染帧另发 command53，正文为单个f32显示比例。宿主完整消费并确认这条遥测，避免将正常移动误报为未实现操作、阻塞后续输入或退出。
- `f1501 → f2150/f2149` 在退出清理16之前可发送 command74，正文为单个u8状态上报。它同样只被消费和确认，不改变生命状态。识别53、74的精确边界后，后续16才能正常到达退出处理。
- 每条可靠记录带 `sequence`。同一连接的新序列才覆盖旧输入；重复/旧序列不重复移动。
- 输入在 `WorldInstance::step` 的 tick 边界消费；`LifeAuthority` 再次校验连接票据、`LifeId`、map/world 与距离上限。

## 3. 控制权限

- 一个连接同一时刻只有一张票据：`AccountId + LifeId + EntityId`。
- 一个生命同一时刻只被一个连接控制；每次新 document 的 hello48 创建独立逻辑组，最新身份组持有控制权；同一组的 op49 物理池共用可靠序号和投影。旧身份组的输入、旧 op49 和离线清理不能夺回控制权，Ready 后仍只重绑同一个活体。
- 被替换的旧 document 保持物理 socket 但只读：服务端看到 `sessions_.current` 为假时丢弃输入，并继续发送空的顺序快照防止原客户端因无流自动重连、再以新 document 抢回控制权；旧组不再收到任何世界投影。`tests/native/world_session_test.cpp` 的 `replacement_pickup_resume` 验证旧输入、旧 resume、旧 ACK 均不污染新 document。
- 旧 `LifeId`、旧代际 `EntityId`、旧 epoch/sequence 都不会命中新生命：`LifeAuthority` 返回 `stale_life`/`unauthorized_connection`/`dead`，`PlayerRegistry` 在移动前拒绝。
- 死亡后的连续按键只进入拒绝日志，不改变尸体位置；重生后旧 ACK/旧输入不会移动新身体。

## 4. 碰撞与移动

`LifeAuthority` 的 `MovementFilter` 由 `WorldInstance` 安装为 `GardenMap::resolve_move`。移动按 `radius/2` 步长推进，遇到多边形墙时尝试单轴滑动；地图边界是实体边界。碰撞半径来自 entity profile（玩家 25，petal 16，mob 30），UI 绘制尺寸没有复用该值。

## 5. 验收

- 原生：`tests/native/world_test.cpp` 覆盖 `join → move → duplicate identity → kill → dead input → respawn new LifeId → old life input rejected → voluntary leave/rejoin`、attack/defend/stop、确定性与碰撞样本。
- 浏览器：`npm run test:browser -- --case W2-G3` 用原版客户端验证四方向移动、attack/defend、停止、死亡后输入与重生新生命；`W2-G2` 验证原版消费 Garden 实体 fixture。
- 表情专项：`npm run test:faces` 检查真实嘴型、攻击眼神、松键恢复和四方向瞳孔；普通 attack/defend 的状态染色插值必须为0，截图与报告写入 `reports/local/faces/`。
- W2 G4/G5：原版 `f2078 → f2442` 的 Continue 发送空可靠请求91，`f1501` 的空请求16清理原UI。服务端保留零血尸体供原UI绘制，Continue 后删除旧身体并分配新LifeId/EntityId与wire代际；新生命有2秒明确本地的伤害保护。
- `tests/native/world_session_test.cpp` 覆盖实际协议批次、旧life/旧resume、唯一拾取与receipt/outbox；W2-04使用真实战斗阵亡与原Continue按钮，无刷新或开发respawn代替。
- `W2-01` 验证初始满health/零shield与四方向移动时脸部保持正向；`W2-abandon` 运行至实际收到周期遥测，再验证连续两次 Abandon → Ready → 新生命。原生测试另覆盖未确认退出投影的物理恢复与旧退出请求重传。

## 6. 残余未知

- 官方 movement speed/acceleration、停止阈值、tick 率。
- command65 field3/zoom的完整游戏语义。
- 完整救援与召唤物规则留W3/W4。本地当前死亡立即删除所属花瓣/弹体，尸体保留至Continue。
- 官方重复连接/旧连接策略；当前是本地“一个账号一个生命、一个控制者”的确定性策略。
