# Desert 生成与移动边界修复

## 物种池

原客户端地图 `reference/52618cae/embedded/maps/desert.tmj` 的大部分区域只写
`desert` 池，少数区域另外指定 `fire_ant_burrow:0.01` 或 `0.025`。
服务端展开 `desert` 时漏掉了 `centipede_desert` 和 `fire_ant_burrow`，因此前者完全
没有自然生成入口，后者只有少数区域的额外生成项。

当前英文 wiki 的 `areas/Desert.md`、`mobs/Centipede_(Desert).md` 与
`mobs/Fire_Ant_Burrow.md` 正文都确认这两种怪物在 Desert 自然生成，且较少见。
`docs/protocol/evidence/desert-mob-audit.json` 对 Desert 录像识别出 57 个蜈蚣头、
570 个身体和 53 个洞穴句柄；其证据身份和提取限制见 `desert-mobs-calibration.md`。
这些是进入视野的观测，并不能直接作为生成概率。

后续按 Desert 录像的普通池首见计数重新校准了全部物种权重：
`centipede_desert` 为 42/1270、`fire_ant_burrow` 为 40/1270，`ladybug_shiny` 人工
保留为 2，并加入录像可见的 `beetle_nazar`；详见
[Desert / Factory 刷怪比例校准](desert-factory-spawn-calibration.md)。原 TMJ 的额外
权重照常相加，蜈蚣身体不占独立生成名额。

## 移动边界

高级 Scorpion 旧逻辑在中心距离 500 的两侧直接切换全速追击和全速后退，因而会反复
跨过同一个边界。现在按剩余距离限制驱动，并限制包括惯性在内的积分位移；抵达后
清除剩余驱动速度，射击后坐与外部冲量仍通过原有路径处理。普通直追和跟随也对有限
终点使用相同限制，避免越过目标中心后每 tick 翻转朝向。

另一个确定的反复翻转入口是 `reverseAtWall`：有惯性的蜈蚣反向后仍可能在数个 tick
内向墙移动，旧代码在每个阻挡 tick 都再次翻转；斜撞墙时保留的侧向滑动又可能让旧
阈值完全漏判。现在以尝试位移中被墙裁掉的分量判断碰壁，仅在该分量仍与当前驱动
同向时反向，保留已选定的离墙方向直到惯性消退。

`world_ecology` 验证普通池抽样、原 TMJ 额外权重和正确身体类型；`world_behavior`
覆盖 Scorpion 从边界两侧抵达、Worker 的直追与 Baby Ant 的被动 Honey 追踪抵达非固体
目标，以及惯性蜈蚣离墙。逃跑在追击分发前独立处理，不受目标距离限位影响。
