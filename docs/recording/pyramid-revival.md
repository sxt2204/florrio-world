# Pyramid 复活与 Bandage

来源为 `data/local/recording/Pyramid`，连接 `page:40411.66`，build
`f7110071a60f81ca27e12ce7fd823fc74b22eb96`。`events.ndjson` SHA256：
`3642c8b962843a59c0c141497da28d40f66fbe1087de08687011a408ec9a3a51`。
本轮定向解码读取 11154 帧、输出 43621 条相关实体记录；存在 656 个解析停止点，
不是整段录像的完整解码。下列结论仅来自列出的可识别记录及英文官方维基。

## Bandage

同一玩家 handle `4654465` 的连续记录：

| Sequence | Tick | 原生字段 |
| --- | --- | --- |
| 90941 | 166986 | HP=1，`effect_flags=32`，Second Chance active |
| 91030 | 166996 | HP=1，`effect_flags=20`；slot1 variant2 talent84 progress254；slot2 variant0 type103 rarity0 progress124 caption0 |
| 91977 | 167171 | HP=1；Bandage progress0，Second Chance cooldown237 |
| 92004 | 167176 | HP=0、render_layer6；slot1 variant0 type30 rarity0 progress254 caption0；slot2 talent84 cooldown237 |

Bandage 生效发送完整效果值20；死亡帧没有将它清零，因此尸体保留该效果。
不对20中的各 bit 单独猜测命名。状态数组紧凑排列，Bandage 到期时换成
Unrevivable；不能将某个图标永久绑定在固定槽位。花瓣状态使用 variant0、
Common 图标和 caption0，倒计时高位128表示 cooldown，其余7位表示剩余比例。

英文 [Bandage](../../reference/wiki/en/petals/Bandage.md) 规定 Undead 无法治疗或加盾，
造成的身体伤害减少75%，伤害不产生掉落贡献；到期自动死亡，随后30秒无法被
Yggdrasil 复活。目录提供各 rarity 的 Undead 时长。实现保留1 HP，并允许行动与救人。

触发后锁定实际生效的 Bandage 槽位。当前 build
`52618caec8c835bda88ce34c17aa6214ef3f7f84` 的 `slot_flags`（field25）
进入 recharge component+20；bit0 由原生 f3969 的移除和换装路径检查，
bit1 绘制 Disable 叉号。完整 WAT 的对应检查位于1677039、1681577行，
提取物及原件身份见
`reports/local/client-update-52618cae/wasm-inspection.json`。服务器发送 bit0，
接入原客户端锁定，不添加画面；请求入口和世界换装也校验同一槽位。

退还槽位天赋时，实际容量至少保留至 Bandage 的位置，主栏和备用栏一起重排，
死亡后完成剩余缩槽。持久层单独记录当前装备布局宽度，避免把备用花瓣误读为
主栏；新 document 则直接按已退还的天赋结算。Disable 不结束已触发的 Undead，
原生效果20和脸部绷带32768保留至尸体。
Shovel 钻地不属于装饰性花瓣的 Disable；Bandage 和其余原生 `isPassive` 花瓣
在钻地首帧、持续期间和出土时保持原来的就绪状态与功能。真正的怪物 Disable
仍可抑制该槽位，且独立发送 bit1。

## Yggdrasil

handle `4590212` 为 Legendary Yggdrasil，type30/rarity4，owner `3179344`；
尸体 `4098904` 的位置为 `(1527.6971435546875, 5817.73828125)`。

| Sequence | Tick | 原生字段或位置 |
| --- | --- | --- |
| 256077 | 198446 | Yggdrasil 出现于 `(1561.0045,5822.5869)`，angle0、attached_source0；目标HP0、render_layer6 |
| 256083 | 198456 | 花瓣接近到 `(1527.7297,5817.7432)` |
| 256125 | 198466 | 花瓣停在 `(1527.6973,5817.7383)` |
| 256561 | 198551 | 花瓣HP0、render_flags1；目标同帧HP255、render_layer16、effect_flags32，并出现 type30/rarity0/cooldown255/caption0 |

这段显示花瓣先吸附并等待，消耗时目标恢复满血，接入原生保护效果和禁止复活图标。
吸附期间angle保持0；无需新画面或额外的客户端附着效果。相邻帧在客户端补帧时可具有
相同接收时间，不能用 `relativeMs` 的单帧差当作服务端精确时长。

英文 [Yggdrasil](../../reference/wiki/en/petals/Yggdrasil.md) 和目录提供装填、贴住后的
激活等待、满血复活、5秒保护、按 rarity 区分的禁止复活时长及 Hel 禁用规则。
搜索半径、接触容差与安全落点仍是本地参数，不能据本段录像宣称精确恢复了所有距离。
禁止复活只在当前局生效：自动重连和局内传送保留剩余时间，
Continue/Abandon 离局及新 document 清除。

## 回归覆盖

`world_continuity_test` 覆盖装填后吸附、贴住后等待、主人离开搜索范围、满血与保护、
重复救援阻止、Bandage 伤害/到期/救人/30秒锁定，以及不同世界时钟下的状态迁移。
`world_session_test` 覆盖原生 variant0/2 图标、紧凑重排、尾槽清理及效果值20。
Bandage 换装回归覆盖锁定槽位的替换、卸下、互换、预设，重复退还/购买槽位、
备用栏重排、Disable、死亡结算和 Continue 后重置；`store_test` 覆盖布局迁移、
重开与幂等结算。`npm run test:bandage` 使用隔离数据库和原客户端实际按键、
拖拽及 Continue/Ready 控件。
