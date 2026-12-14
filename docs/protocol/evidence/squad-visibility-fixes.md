# 小队状态与发送视野

## 原件身份与小队状态

当前原件为 `reference/52618cae/client.wasm`，SHA256 为
`049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`。
`wasm2wat` 的函数 869 接收成员 flags 和 flower 引用：

- `flags & 1` 进入成员显示路径。
- 有同一世界的有效 flower 时，从 flower 读取实际状态和血量。
- 缺少 flower 时，`flags & 4` 进入未知状态的原生 `?` 显示；没有该位则进入死亡显示。

该 `?` 文本来自原件内存地址 418247，函数 869 的对应分支以长度 1 交给文本渲染器。

本次只使用上述已确认的位，不推断 bit 2 的其他含义。服务端原来固定发送 flags=1，
且从成员尚未发布的 LogicalSession 读取旧 body。现在从该成员世界的 PlayerRecord
读取 phase 和当前 body，存活发送 5，非存活发送 1。即使成员自己尚未发布死亡或复活，
其他成员收到的 roster 也会立即引用权威状态。远处小队和公会花朵仍保留其原有引用，
避免收窄普通视野后丢失原生小地图标记。

## 录像范围

完整统计与原始帧定位见 `recorded-visibility.json`。输入源为 Garden-2、Garden-3 的
`events.ndjson`，文件 SHA256 随报告保存；录像原件 build 为
`367f7f58cf1d58cdab9c5375804f83d84adb471f`。

统计只接受已知布局、完整且不重叠的实体记录，配对同帧显式 camera 坐标。排除
蜈蚣头和身体类型 12/13，因为可见尾节会额外保留画面外的引用链。进一步选择已装备
Ultra Antennae、装备转换至少一秒后、camera 与所跟随花朵位置一致的记录：

| 录像 | 样本 | 水平近表面绝对距离 P99 | 垂直近表面绝对距离 P99 | input.zoom |
| --- | ---: | ---: | ---: | ---: |
| Garden-2 | 848 | 3150.96 | 1908.15 | 1 |
| Garden-3 | 1332 | 3160.07 | 1843.08 | 1 |

近表面距离为 `abs(entityAxis - cameraAxis) - displayRadius`。完整记录可能来自
自然出生、初次基线、恢复重传或进入发送范围，不能把每一条都当成 AOI 进入事件；
少量相机跳变和投影转换也会产生比此处更远的记录。

据此将旧的 `4096 * vision` 圆形发送范围改成矩形：

```text
vision = 1 + visionDelta
zoom = clamp(acceptedInputZoom, 1, max(1, 1.2 * vision))
halfWidth  = 1100 * vision / zoom + 128
halfHeight =  630 * vision / zoom + 128
```

1100×630 是基础半宽、半高，128 是固定世界单位余量；均为录像校准的本地取值，
不宣称恢复了官方服务端精确常数。实体使用显示圆与矩形的相交判断，保留边缘大实体，
并继续保留分节 leader、花瓣 owner 和附着弹体 source 等原生渲染依赖。查询沿用空间
网格，矩形判断采用距离平方，不增加全世界扫描。

## 缩放依据

两个录像的 input.zoom 都为 1，因此非 1 缩放依据原件代码，不能由这些录像拟合。
录像原件函数 1971 和当前原件函数 2421 均把用户缩放限制在
`[1, 1.2 / serverCameraZoom]`，相机同时使用服务端缩放和用户缩放。
协议角色 `view_zoom` 在录像 build 的字段编号为 61，在当前 build 为 51。

服务端相机字段仍只发送 `1 / vision`；AOI 另除以已接受的用户 zoom，避免重复缩放。
PlayerRecord 仅在输入通过当前连接、life、sequence 与 finite 校验后更新 zoom；
新生命和控制者重绑时重置为 1。超出原生范围的输入在选择视野时进一步夹持。

## 复现与验证

```sh
python3 -m tools.recording.audit.visibility --output /tmp/recorded-visibility.json
ctest --test-dir build/world/native --output-on-failure -R '^world_world_session$'
```

审计脚本不输出身份令牌、聊天或可靠请求正文。可选 `--cache-dir` 复用本地提取缓存。
回归覆盖远处队员、未发布的死亡和复活、矩形角点、显示半径相交、Antennae 装卸、
输入缩放、NaN/旧 sequence/旧 life 隔离、重生重置及 4200 实体的切换和重传压力。
