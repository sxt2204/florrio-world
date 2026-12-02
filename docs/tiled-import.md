# 导入自有 Tiled 地图

冻结原版 World 的 29 图编译入口为 `python3 tools/maps/compile_world.py`，逐图身份、typed 对象、传送引用及启用边界见 [World 地图编译](world-maps.md)。本页以下命令用于自有地图，不把自定义 `portal` 属性当成原版 `warp` 格式。

将自有正交 Tiled JSON 地图、外部 tileset 及图片放在同一输入目录树。运行时会按相对路径解析依赖。

```sh
npm run map:import -- /path/to/source /path/to/build/maps
npm run test:maps
```

成功后，`index.json` 列出地图、依赖的 SHA-256、对象计数和有向传送图。每张图的 `.compiled.json` 按内容摘要命名。编译失败时，`report.json` 记录失败来源与错误，最近一次成功发布的 `index.json` 仍可读取。

导入器读取有限地图及无限地图的分块数据，接受 JSON GID 数组和 Base64 编码，支持 gzip 和 zlib。它保留各层的可见性、透明度、偏移和原始属性，并计算组嵌套后的值。图块碰撞形状与图块画面边界分别记录。形状支持矩形、多边形、折线、点和椭圆。

跨图入口使用对象类型 `portal`，属性 `destinationMap` 为相对入口地图的 Tiled `file` 属性，`destinationId` 为目标地图中对象 ID 的 `int` 属性。每条边独立声明。同地图的 Tiled `object` 类型属性使用本图 ID。缺失目标会使编译失败。

`.compiled.json` 是离线几何和资源索引产物。配置宿主启用地图、运行跨图迁移以及地图语义规则均是独立工作。
