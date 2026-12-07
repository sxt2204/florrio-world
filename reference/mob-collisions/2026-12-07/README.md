# Mob 碰撞图归档：2026-12-07

保存原站 `https://florr.io/mobs/collisions/{id}.svg` 的 ID 1–84，全部 HTTP 200，共 1,998,932 字节。原始 SVG 保持下载时的字节内容。抓取时间为北京时间 2026-12-07 18:35:55–18:36:09。

- [index.html](index.html)：可离线打开的 84 图图库，支持搜索、形状筛选和查看参数；独立于游戏客户端。
- [manifest.json](manifest.json)：每项 URL、抓取时间、HTTP 元数据、字节数及 SHA-256。
- [geometry.json](geometry.json)：原 SVG 坐标、圆/胶囊拟合、候选归一化参数与 ID/sid 对照。
- [catalog-context.json](catalog-context.json)：分析时冻结的本地目录身份和半径，来源 build `52618caec8c835bda88ce34c17aa6214ef3f7f84`。这不表示 SVG 已绑定该 build。
- [接入分析](../../../docs/mob-collisions.md)：当前实现、改动范围、证据边界及验证建议。

解析结果：51 个中心单圆、11 个单胶囊、22 个组合；合计 84 个圆、41 个胶囊。33 项不能继续用中心单圆准确表示。ID 57 为 Target Dummy，虽不在当前 Mob 目录中，仍完整保存；ID 84 为 Crystal 地图对象。

所有 SVG 为 `viewBox="0 0 300 300"`。红色 path 是提取对象，蓝色虚线仅用作候选参考半径；其与协议 radius 的等值关系、方向和状态变化尚待实测。`localPrimitives` 是图示相对参数，不是已恢复的原服世界单位常量。SVG 路径的圆整和曲线近似也会带来微小误差。

在仓库根目录运行：

```sh
# 离线校验所有原件、参数和图库；不依赖当前应用目录或网络。
python3 tools/mobs/collisions.py verify

# 从归档原件及冻结的 catalog-context.json 重新生成参数和图库。
python3 tools/mobs/collisions.py analyze

# 获取新快照：目录必须尚不存在，避免覆盖现有证据。
python3 tools/mobs/collisions.py fetch --output reference/mob-collisions/NEW-SNAPSHOT

# 提取算法和归档回归测试。
python3 tests/mob_collisions_test.py
```

原站 URL 可变；`Last-Modified` 是 HTTP 元数据，不能当作官方发布日期或构建身份。本次仅归档与分析，未更改服务端运行时碰撞逻辑。
