# 录像 WebSocket 分析工具

Python 3 标准库实现，输入为 `tools/recorder-extension` 导出的目录或 `events.ndjson`。
不需要浏览器、录像视频、第三方 Python 包或网络连接。`versions.py` 独立冻结两版的
外层 codec、可靠消息 XOR key 和实体 schema，不读取当前服务端常量：

| 客户端 | build |
| --- | --- |
| 历史录像 | `b7216fcfdce20df7d438dec9bec4a7284e66f6f3` |
| 2026-12-04 更新 | `367f7f58cf1d58cdab9c5375804f83d84adb471f` |

默认按每条物理连接 guest hello 中的协议、资源两个 build hash 选择版本；两者必须一致。
只有 resume hello、缺少 guest hello 的录像须用 `--build` 明确指定，未知版本不会猜测。

在仓库根目录运行：

```sh
# 每条物理连接的方向、opcode、字节数、tick 范围和错误
npm run analyze:recording -- summary data/local/recording/Target-Dummy

# 导出帧；从头维护 codec 状态，然后才应用时间/连接/方向筛选
python3 tools/recording/analyze.py frames data/local/recording/Target-Dummy \
  --from-ms 34000 --to-ms 35000 --direction server-to-client \
  --hex --output /tmp/dummy-frames.ndjson

# 独立核对实际 WebSocket.send 提交的出站数据（包括 Blob）
python3 tools/recording/analyze.py summary data/local/recording/Target-Dummy --source api

# 缺少 guest hello 时显式选择历史版本；也可使用上表的新 build
python3 tools/recording/analyze.py summary data/local/recording/Target-Dummy \
  --build b7216fcfdce20df7d438dec9bec4a7284e66f6f3

# 查找已知 full 几何/mob 前缀；输出均明确标记 scan-candidate
python3 tools/recording/analyze.py entities data/local/recording/Target-Dummy \
  --order tick --output /tmp/dummy-entities.ndjson

# 指定完整 handle 时，额外读取该实体的 sparse 字段
python3 tools/recording/analyze.py entities data/local/recording/Target-Dummy \
  --handle 0x18e7c167 --order tick --output /tmp/dummy-timeline.ndjson

# 按 mob 类型、稀有度聚合半径；57 为 Target Dummy
python3 tools/recording/analyze.py radii data/local/recording/Target-Dummy \
  --build b7216fcfdce20df7d438dec9bec4a7284e66f6f3 \
  --mob-type 57 --output /tmp/target-dummy-radii.json

npm run test:recording
```

`frames`、`entities` 输出 NDJSON；`summary`、`radii` 输出 JSON。`--connection` 可重复；
`--sequence` 定位某条原始事件，`--from-ms`/`--to-ms` 使用录制的 `relativeMs`。
所有筛选发生在顺序解码之后，不会因截取片段而重置状态。`--hex` 显式输出原始/逻辑字节和
可靠消息的不透明正文，可能包含账号凭据；默认帧输出省略这些字节。
录制 gap 和解码错误也会进入实体输出的 `diagnostic` 记录及半径报告的 `diagnostics`。
也可通过 `python3 -m tools.recording.analyze` 运行，或从 `tools.recording` 导入各模块。

## 分层与可复用接口

- `protocol.py`：有边界检查的 little-endian / u32 varuint / UTF-8 reader、双向外层
  codec、带输出大小限制的 raw LZ4、可靠消息 XOR。Python 整数计算避免 PRNG 溢出。
  两版 codec 各与 476 组原 Wasm golden samples 逐字节、逐状态对照，共 952 组。
- `versions.py`：不可变的版本定义；旧版四字节与新版五字节 body key 分开维护。
  `Codec(build=...)`、实体 reader 的 `build=...` 接受完整 hash 或注册的 `BuildSpec`；
  低层接口为兼容历史脚本默认旧版，事件分析接口必须从握手或 `--build` 确定版本。
- `analyze.py`：逐行读事件；保留 `target:requestId` 物理连接身份，为每条连接独立维护
  TX/RX。握手的 wallTime/timestamp 对将 CDP 单调时钟转换为 epoch 毫秒；
  原始 `sequence`、接收时间和相对时间都保留。
- `api_frames`：按 target、executionContextId、apiSocketId、sendOrdinal 重组分片，
  再按 sendOrdinal 排序，兼容 Blob 转换完成顺序不同于发送顺序。缺片、重复片、序号缺口
  明确报告；缓存限制为 64 MiB。API 与 CDP 证据分开读取，不重复推进同一次发送的 codec。
- `entities.py`：读取 snapshot 头、已知 full 几何/mob 前缀及指定 handle 的 sparse 字段。
  `--field-types /path/types.json` 可扩展已确认的 sparse 类型，例如 `{"16":"B"}`。
  支持类型：`B/H/I/f/d`、`varuint`、`string`、`descriptor`（type+可选 rarity）、
  `pair`（两个 varuint）、`rgb`、`bytes14`、`equipment`、`death_source` 和
  `loot_descriptor`。新版覆盖 44 个已确认 sparse 字段，包括相机 X=62、Y=68。
  未知字段、未知 variant 保留已读前缀、错误和停止位置，不猜测后续边界。

## 证据边界

外层帧解码、解压和实体识别是不同层。Discord 等非游戏连接及文本/control frame 只导出
原始元数据，不送入游戏 codec。某方向遇到缺失或无效 payload 后，后续状态标记不可用，
另一方向继续分析；解压失败不会回退已经消费的外层 codec 状态。
握手 build 不一致、未知或不符合显式指定值时，两方向均停止。迟到的握手不会恢复此前
已经丢失的 codec 状态。每帧保留 `buildHash`；汇总的 `buildHashes` 可包含两个版本，
此时顶层 `buildHash` 为 null，不把混合结果标成同一版本。

世界协议没有通用的实体记录长度，目前也未恢复所有 full 组件和可靠命令的长度。
`entities` 在 snapshot 头之后搜索已知结构，其结果是候选记录，不是完整世界状态重放，
不能据此声称没有出现某实体。未知 full 布局不会被当作空字段跳过；可靠消息只解释
首条 sequence/command，后续正文保留为不透明数据。

新版 full 几何仅支持 component list `[2, 7]` 或固定 u32 mask `0x42`，其 payload 顺序为
`flags, radius, x, parent, y, angle`。新版 header XOR 为 68，arrival bit 为 2，
skip-components bit 为 8；未确认的 full schema 会报错或不产生扫描候选。

历史版固定 full mask 的位序与 sparse 文档的组件命名不能混用：`f2095` 的 mask bit 15
安装 `f1234`，即 sparse field 52 使用的 mob 组件。录像中的木桩 full mask 为
`0x024080ea`，工具读取已确认的几何、外观和 mob descriptor，保留后续 10 字节为
`opaqueSuffixHex`，并检查下一记录的边界。`radii` 只纳入通过这一布局与边界检查的候选，
保留完整 handle、事件号、tick、记录偏移、半径字节偏移和 f32 原始字节。

snapshot 头的长度字段按 `blockBytes` 原样记录，不能把它直接用作删除区 seek 长度：
本录像 seq52 的该值是 1645，但删除数为 0、删除区仅 2 字节。
逻辑轨迹应按 epoch/tick 分析；同一会话的并行 socket 可能晚到。
`--order tick` 仅排序输出候选，跨独立录制、会话和 epoch 的实体状态仍须由调用者区分，
工具不按 URL 自动合并会话，也不把按 tick 排序等同于原客户端实际应用顺序。
Target Dummy 录像部分连接只有 resume hello，重现全部 48 条观测时须显式指定历史 build；
自动选择只分析带有可核对 guest hello 的连接，其余连接输出缺少版本的诊断。

## Target Dummy 半径

来源：历史 build 的 `data/local/recording/Target-Dummy/events.ndjson`，48 条匹配记录，
8 个不同木桩 handle。原始事件 SHA-256 和所有定位信息保存在
[`target-dummy-radii.json`](../../docs/protocol/evidence/target-dummy-radii.json)。
不含账号凭据的八条真实记录片段作为独立回归夹具保存在
`tests/fixtures/target-dummy-records.json`，测试不依赖本地录像存在。

| 稀有度 | 原始 f32 半径 | 使用倍率 |
| --- | --- | --- |
| Common | 25 | 1 |
| Unusual | 30.000001907348633 | 1.2 |
| Rare | 37.5 | 1.5 |
| Epic | 47.5 | 1.9 |
| Legendary | 75 | 3 |
| Mythic | 125 | 5 |
| Ultra | 200 | 8 |
| Super | 325 | 13 |

服务端 `rarity_radius.hpp` 使用上述八档倍率，同时作用于普通 mob 的显示/碰撞和出生空间
校验；木桩的 Common 基础半径为录像测得的 25。倍率应用到其他物种是本地规则，录像
没有证明所有物种都采用同一倍率，也没有提供它们的 Common 基础半径。
Unusual 的约 0.000002 差异是保留在证据中的 f32 值；本地使用十进制倍率 1.2。
Eternal/Unique 未录到，普通 mob 保留原先线性本地值，木桩保留原先的 25，不外推为实测值。
