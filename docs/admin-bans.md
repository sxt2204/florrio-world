# 管理页账号封禁

在 `/admin` 的用户存档中，可选择限时封禁（秒、分钟、小时、天）或永久封禁，并可解除现有封禁。列表显示封禁标记，存档显示截止时间。限时封禁按服务器 Unix 时间自动失效；无需重启服务器或重新登录。封禁状态写入 schema 32 的 `account_bans`，重启后继续有效。

`PATCH /world/admin/users/{publicId}/ban` 使用管理员 Bearer 身份，JSON 为 `{"version":"0","durationSeconds":3600}`。`version` 取用户查询返回的 `banVersion`；它独立于库存、经验的 `version`，并发修改封禁返回 `409 version-conflict`。`durationSeconds` 为 1–4294967295 的整数，`null` 表示永久，`0` 表示解封。用户查询中的 `ban` 为 `null` 或 `{"permanent":false,"expiresAt":1790000000}`；永久封禁的 `expiresAt` 为 `null`。

封禁通过原客户端 profile 的已有字段显示。没有添加游戏画面、修改原客户端或写入客户端内存。当前 `52618cae` 的静态证据位于 [new.wat.gz](../reference/52618cae/evidence/protocol/new.wat.gz)：

- `f2545` 第 1285–1519 行：昵称之后读取封禁存在位及 unsigned varuint64 截止时间，保存到 `5650776`，存在位保存到 `5650784`；随后读取另一个 packed boolean，下一整数读取时对齐。
- `f2245`：使用 `UI/Banned/TimeLeft` 显示截止时间与世界 Unix 时间之差；`9223372036854775807` 对应 `UI/Banned/Permanent`。
- `f2244`：通过 `UI/Banned/Account` 显示 profile 中的公开账号 ID。

服务端在登录或切换身份时读取封禁，管理员修改后更新该账号全部逻辑会话。发布与请求处理仅检查内存中的截止时间，不逐帧查询数据库。封禁终止当前游戏、取消待处理输入与 Forge，并阻止后续游戏命令；连接池重连和新文档登录仍受限制。保留正常传输确认与快照，让原客户端持续显示封禁信息。解封或到期后发送更新的 profile，恢复原生 Ready 入口。

验证：`npm run test:ban` 检查原客户端在线封禁、剩余时长、永久封禁、文档刷新、手动解封、自动到期和移动端布局；截图与结果保存到 `reports/local/ban`。`world_session` 覆盖绕过请求、连接池恢复与到期后的 Ready；`tests/admin-http.test.mjs` 覆盖管理员权限、非法时长、并发冲突、持久化及封禁版本独立性。
