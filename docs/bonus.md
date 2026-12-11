# Activate Bonus

使用原客户端的 Shop → Bonus 面板领取奖励，原生进度轮、Activate 按钮、
倒计时与 Activate automatically 方框均由原客户端绘制和响应。服务端保存领取
时间、连续领取次数与自动激活偏好；数据库自动迁移至版本 14，刷新与重启后恢复。

## 规则与依据

- 每次激活持续 3,600 秒，离线期间继续计时。
- 距上次激活 82,800 秒（23 小时）后可再次激活。
- 距上次激活不足 165,600 秒（46 小时）时延续连续次数，否则从第一次重新开始。
- 前六次为 2 倍掉落，第七次为 3 倍，随后进入新的七次循环。
- 只增加 Common 至 Ultra **怪物**成功掉落的花瓣数量，不增加抽取次数、稀有度或经验。
  Super 及以上怪物不受 Bonus 影响。
- Legendary Clover 的额外掉落与 Bonus 相加；例如 2 倍 Bonus 加上 Clover
  触发得到 3 份。每名获奖玩家按自己的 Bonus 与装备结算。
- 自动激活默认开启。原客户端在游戏中检测到奖励可用时发送与手动领取相同的请求；
  服务端统一校验冷却，不依据客户端声称的时间或倍数发奖。

英文 wiki 的 [Shop](../reference/wiki/en/items/Shop.md) 与
[Clover](../reference/wiki/en/petals/Clover.md) 确立奖励范围、七次循环和叠加方式。
Shop 的冷却描述同时出现“每 23 小时”和“持续一小时后再等 23 小时”，因此精确
边界以原客户端为准：`f2114` 与 `f3969` 直接比较激活时间加 `82800`，
`f2114` 与 `f878` 以激活时间加两次 `82800` 判断连续奖励是否过期。

当前依据为 build `52618caec8c835bda88ce34c17aa6214ef3f7f84`，Wasm SHA-256
`049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`。
REA 对原件的静态校验记录为
`ev_178576987b27f2d239e8126ab747c1e9b764775257b0937c64c74115f9682ec7`，
完整本地输出在 `reports/local/bonus/rea-wasm.json`。该记录仅解码和校验原件，
运行行为由下面的原客户端探针和浏览器测试另行验证。

## 协议与结算

[协议依据](protocol/bonus-52618cae.json) 记录了以下入口：

| 入口 | 格式与原客户端依据 |
| --- | --- |
| C→S `activate_bonus`（11） | 无负载；手动 writer 为 `f3766`，自动 writer 为 `f3969` |
| Profile 扩展 11 | 可选的激活时间：`present:u8` 与存在时的 `timestamp:f64`，Unix 秒 |
| Profile 扩展 12 | 连续领取次数：`varuint`；`f878` 用模 7 结果驱动原生进度轮 |
| Settings 扩展 1 | `auto_activate_bonus:bool`，与配装及其他偏好独立保存 |
| 掉落实体 `loot_count` | 真实数量沿用原生堆叠掉落及拾取动画字段 |

领取在单个 SQLite 即时事务内更新奖励、档案版本和幂等操作记录。重发相同请求、
多个连接同时领取或领取提交失败均不会重复发奖、推进次数或延长计时。拾取时
以带数量的唯一掉落记录入库，后续档案同步与确认沿用现有 outbox。

## 验证

- `ctest --test-dir build/world/native --output-on-failure --parallel 4`：
  覆盖时间边界、跨重启恢复、旧存档迁移、事务回滚、并发领取、请求重放、
  2/3 倍数量、Super 排除、个人奖励、Clover 相加、堆叠掉落投影和拾取确认。
- `npm run test:unit`：协议规格、原件身份及现有 JS/HTTP 行为。
- `npm run probe:bonus`：仅添加测试导出，执行原件 `f2545` 与 `f2418` 读取
  C++ 生成的档案和设置；所有非导出 Wasm section 保持原件哈希。
- `npm run test:bonus`：通过原生按钮及方框测试手动领取、自动激活、偏好持久化、
  第七次奖励、下一轮和刷新恢复；临时数据库与日常存档隔离。

浏览器截图、协议探针和测试报告输出至 `reports/local/bonus/`。
