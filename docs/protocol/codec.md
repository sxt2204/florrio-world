# 当前构建的帧变换与原件对照

本文适用于 2026-12-04 观测的 build `367f7f58cf1d58cdab9c5375804f83d84adb471f`。本层只变换一个 WebSocket binary message，不解释可靠命令、身份或实体。版本参数集中在 `server/wire/protocol.hpp`；旧构建的协议文档原样保存在 `reference/2026-12-04/evidence/client-update/baseline-docs/`。

## 原件与证据

原 Wasm 为 `reference/2026-12-04/client.wasm`，SHA-256 `0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10`。WAT SHA-256 为 `df14f91b1937086128667bbadd429515517a94d669e0c34226c1a8708b130b8a`，REA evidence 为 `ev_9202cbadd9bab99ac8509cdd79842c5b403e615a2a47906b5efcecc3abd613c3`。完整指令和比较记录在快照的 `evidence/client-update/` 中。

新原件的发送与接收 wrapper 分别为 `f4212`、`f5957`，原函数表槽为 1524、1525；函数表导出 `xg`，内存导出 `Nf`。`tools/client/codec-probe.mjs` 使用这些原函数生成 fixture；它不建立游戏连接，也不注入世界或 UI 状态。

探针参数结构仍为 `{payloadPointer:i32, length:i32, statePointer:i32, inverse:u8}`，偏移依次为 0、4、8、12。传入状态区为两个 little-endian u32：TX 在偏移 0，RX 在偏移 4。原件与宿主均为每个物理连接独立保存状态；新的物理 socket 从初始状态开始，逻辑会话恢复不复用旧 socket 的 codec 状态。

## 当前参数与算法

PRNG 每步为：

```text
state = (uint64(state) * 128380 + 1365) % 2147483456
```

| 方向 | 初始 state | 表 seed | 固定位置交换顺序 | 原样通过的 opcode | 置换次数 |
| --- | ---: | ---: | --- | --- | --- |
| C→S | 3075803586 | 2108451519 | 3,66,64,65,67,48 | 3,48,64,65,66,67 | `next % 11 + 1` |
| S→C | 2753352897 | 2430902208 | 0,64,4 | 0,4,64 | `next % 1 + 1` |

固定置换表包含 0..99，先按对应 seed 执行 99 到 1 的 Fisher–Yates，再按表中顺序将每个保留 opcode 交换到自身下标。保留 opcode 连同正文原样通过，不推进状态。

其他合法帧先推进一次 PRNG，取得首字节置换次数；按方向应用置换或逆置换。再推进五次，各次结果的低八位组成 `key[0..4]`。正文下标从原帧 1 开始，对每个 `i >= 1` 执行 `bytes[i] ^= key[i % 5]`。因此每个合法非保留帧推进六次状态。S→C 虽然固定只置换一次，仍有第一次 PRNG 推进。

与旧构建相比，PRNG 参数、初始状态、置换 seed、置换次数和正文 key 长度都改变。只替换 opcode 表不能适配。内层可靠正文另有 256 字节静态 XOR，见 [transport.md](transport.md)；它不是这里的五字节动态 key。

本地 `Codec` 先验证输入，再提交状态。空帧和首字节 >=100 在推进状态前被拒绝。原件空帧为 no-op，超范围首字节会读取置换表后的内存；fixture 保留观察值，本地不把该内存行为当作合法协议。

## 验证

`fixtures/codec-original.json` 保存原件身份、输入、输出及两方向的前后状态；`codec-original.tsv` 是供原生测试读取的镜像。共 500 个样本：476 个合法样本要求字节和状态完全一致，24 个空帧或超范围样本验证本地明确拒绝。覆盖四个函数分支、0..99 的全部 opcode、连续帧中夹杂保留 opcode，以及短帧和 4097 字节正文。

```sh
node tools/client/codec-probe.mjs
node --test tests/client-codec-fixture.test.mjs
cmake --build build/world/native --parallel 4 --target world_wire_test
ctest --test-dir build/world/native --output-on-failure -R world_wire
```

更新后的原生 wire 测试已逐条通过当前 500 个原件样本。实际连接、恢复、多物理 socket 和完整原 UI 的结果必须查看本次浏览器报告，codec fixture 本身不证明这些上层流程通过。
