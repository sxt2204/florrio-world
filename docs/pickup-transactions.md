# W2 拾取提交契约

W2 提前实现 P0 中拾取必需的库存、操作账本、档案版本、通知 outbox 和迁移。当前普通合成和主副栏配装已接入，见[本地合成与配装](economy.md)；完整经济、XP/钱包等仍由 W5 实施。`server/store/guests.*` 不把本地掉落规则当成官方经济规则。

## 提交边界

`Guests::pickup(token, drop_key, type, rarity, count, rules_version)` 只接收权威世界在 tick 内确认的拾取请求。活体按当前拾取范围判定，在线玩家阵亡后持续收取死亡点 1000 单位内的个人掉落，直至退出或复活。`drop_key` 必须由服务端生成，在同一掉落的所有竞争者、重复发布和重连之间不变；世界进程重启的新掉落须有新的命名空间，不能以 wire handle 或可复用 EntityId 单独作 key。

一次 `BEGIN IMMEDIATE` 内依次执行：

1. 按全局唯一 `drop_key` 查已提交操作；同账号、同参数指纹返回原结果，异账号返回 `drop-already-claimed`，同 key 异参数返回 `operation-conflict`。
2. 验证已识别账号、类型/稀有度/数量边界及整数上限。
3. 更新库存与档案版本，写不可变 `pickup_operations`（参数 SHA-256、规则版本、数量、版本、提交后余额）及 `pickup_outbox`。
4. `COMMIT` 成功后才返回 `committed=true`；世界此时才能删除掉落、投影拾取动画和库存结果。

`replayed=true` 表示已经提交的同一操作，只能恢复结果，不能再次奖励。每个 `Guests` 对象用 mutex 串行调用，独立连接通过 SQLite 写锁和全局唯一约束竞争同一掉落。普通连接的忙等待为 250 ms。模拟回调和奖励写入各用独立连接，遇到写锁立即返回。写入失败时世界保留掉落和击杀批次，0.5 秒后重试。通知确认遇到写锁则留到后续回执继续处理。WAL 达到 1000 页后由独立线程用单独连接执行 PASSIVE 检查点。

文件存档的宿主使用一个后台写线程处理击杀和拾取。每张地图各允许一批击杀和一批拾取在途，每批最多 128 条。所有地图的新提交在同一 tick 内共享 0.5 ms 等待预算，超时后逐 tick 非阻塞查询结果。等待期间按接触时的角色和掉落锁定后续拾取，提交成功后才移除掉落并发出拾取事件。正常停服时，宿主等待在途写入结束，再提交地图中排队的奖励。私有内存库仍同步执行。

管理页 `databaseCallbacks` 统计模拟线程的回调耗时。达到 30 ms 的后台写入和前台回调分别在标准错误输出 `Slow reward write` 和 `Slow reward callback`，包含操作、记录数和耗时。

库存和版本使用有符号 64 位可检查整数，SQL 约束要求 `typeof(count/version)='integer'`，避免 SQLite 整数溢出后自动转浮点。数量为正、类型为 1..65535、稀有度为 0..9 是存储格式边界，实际可掉落类型/档位仍由当前内容与规则校验。默认操作规则身份是明确本地的 `w2-local-pickup/1`，调用者可传实际规则包身份。

## 持久化与通知

SQLite 文件存档使用 WAL、`synchronous=NORMAL` 和外键。大多数事务提交时无需单独同步 WAL，检查点仍会同步。断电或操作系统崩溃时，最近已提交的事务可能回滚。`cache_size` 按连接设置，主连接 32 MiB，模拟连接和奖励写入连接各 16 MiB，检查点连接 4 MiB，合计目标 68 MiB，按需分配。

`user_version` 与客户端 build 分离。首次建库以及旧版本迁移同样在事务内完成；旧 guest token 与已有库存保留；未来版本拒绝启动且不降级。迁移 SQL 的 SHA-256 保存于 `schema_migrations`。

`Guests::identify` 在返回账号前调用幂等的 starter 事务：5 Common Basic（type=1, rarity=0）加 1 Common Rose（type=5, rarity=0），并把五个 Basic 放入活动槽 0..4。`profiles.starter_granted` 与库存、`equipment` 和档案版本在同一个事务提交；已有账号首次在此版本登录也获得一次赠送。重连、重启、复活均不重新赠送，原有战利品保留。库存数量包含已装备副本，赠送不创建掉落 claim 或拾取 outbox。

`inventory(token)` 与 `profile_version(token)` 是重连/重启后的权威恢复源。`pending_pickups(token)` 只返回该账号已经提交、尚未标记投递的通知，按操作顺序有界读取。`acknowledge_pickup(token,key)` 幂等标记通知，不改变库存或操作账本；调用者应在实际可靠投影被确认后调用。库存快照和动画的重复消费不能重新调用奖励逻辑。操作账本有禁止 update/delete 的 trigger。

停服后可按[存档清理说明](../INSTALLATION.md#清理旧存档记录)归档旧世界的操作。脚本在独占事务内临时移除删除保护并恢复原触发器，失败时整个事务回滚。

## 验收

`tests/native/store_test.cpp` 覆盖：新身份与恢复、starter 赠送/槽位、旧账号并发登录只赠一次、赠送事务回滚、同 key 重放、异参数/规则身份冲突、未知账号/非法参数、两个账号在独立 SQLite 连接上同时争抢、重启恢复库存/版本/未投递通知、跨账号 ack 拒绝、不可变账本、旧库迁移和未来版本拒绝。`tests/native/world_session_test.cpp` 从真实 `WorldInstance` 接近拾取，验证 drop 在提交后才删除、profile 命令携带绝对库存、receipt 驱动的 outbox 确认和独立宿主重启恢复；浏览器 `W2-05` 用三个隔离原客户端争抢同一掉落并重启，断言三份库存中的新增战利品合计恰为 1。

故障夹具在 outbox 插入前安装 SQLite trigger，强制在库存/版本/操作已写但 commit 尚未发生时失败；验证四者全部回滚，并用同 key 成功重试。另测库存与版本 `INT64_MAX` 边界、写锁饱和的有界失败，确认没有浮点余额、残留事务或半份经济结果。

执行：`ctest --test-dir build/world/native -R world_store --output-on-failure`。这证明本地事务契约，不证明官方掉率、共享奖励或新号赠送规则。
