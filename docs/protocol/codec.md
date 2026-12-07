# 当前构建的帧变换与原件对照

本文适用于 2026-12-07 15:00:55（Asia/Shanghai）观测的 build `8dc46ade67d906996cddb2913fa0dda2966e98be`，官方发布日期未知。参数唯一来源是 `protocol/builds/8dc46ade.json`，当前选择由 `data/client.json` 决定。迁移前文档原字节保存在 `reference/8dc46ade/evidence/client-update/baseline-docs/`。

原 Wasm 为 `reference/8dc46ade/client.wasm`，SHA-256 为 `0c93a1070998824cdc0247f48668a9e05fb21f9280c298257db16b94a0af77bd`。WABT 1.0.42 解码 WAT 的 SHA-256 为 `734d8dd12bfcaa5833fee94a0cecec356041547ed7e89c64be3f779a544b133b`；REA evidence 为 `ev_9e61abc7182e71057ab4125aef60b4af8b4e440b58018d2de0dcd49eadf2f526`。

原发送/接收 wrapper 为 `f4221`、`f5635`，导出表 `yg` 的槽位为 **1356/1357**，内存导出仍为 `Nf`。来源、精确指令及内存中的可靠密钥见 `reference/8dc46ade/evidence/codec/codec-facts.json`。独立原函数表执行探针在 `evidence/protocol/protocol-codec-probe.mjs`，只调用原 allocator 与 codec，所有 host imports 均抛错，不运行 constructors、main、UI 或网络。

## 算法

```text
next(state) = (uint64(state) * 78844 + 469) % 2147483584
```

| 方向 | 初始状态 | 置换 seed | 保留位置交换顺序 | 原样通过的 opcode | 置换次数 |
| --- | ---: | ---: | --- | --- | --- |
| C→S | 1478854210 | 511502143 | 3,66,64,65,67,48 | 3,48,64,65,66,67 | next % 3 + 1 |
| S→C | 1156403521 | 833952832 | 0,64,4 | 0,4,64 | next % 2 + 1 |

置换表含0..99，先按 seed 做99到1的 Fisher–Yates，再依顺序把保留 opcode 交换到自身下标。保留帧连同正文原样通过，不推进状态。

其他合法帧先推进一次状态决定置换次数，再推进 **五次**，结果低八位组成 `key[0..4]`；每个 `i>=1` 执行 `bytes[i] ^= key[i%5]`。每个非保留帧总共推进 **六次**。原 client wrapper 中的 `(next%3+1)&3` 和 server wrapper 中的 `(next&1)+1` 分别等价于表中表达式。

每个物理 WebSocket 都持有独立 TX/RX 状态，包括恢复逻辑会话时新建的 socket。必须按实际发送顺序编码；不能编码后重新排序帧。

相对 `c9b02d71`，PRNG 常量、初始状态和 seed 全变，置换模数14/1→3/2，正文 key4→5字节，状态推进5→6次。内层可靠正文另有256字节静态 XOR，见 [transport.md](transport.md)。应用层 typed `I` 仍为逻辑值 ROTL17 后写 little-endian，原件读后 ROTR17；原始组件mask、物理长度、varuint和浮点数不旋转。

## 验证

原函数独立观察500例，其中476例符合本地输入策略，全部核对输出和前后状态；440例输出相对上一版变化。范围含四个函数分支、全部0..99 opcode、保留帧与连续帧、短帧及4097字节正文。空帧和opcode>=100的24例仅保留原件观察，本地在推进状态前拒绝。

```sh
node reference/8dc46ade/evidence/protocol/protocol-codec-probe.mjs
node tools/client/codec-probe.mjs
node --test tests/client-codec-fixture.test.mjs
ctest --test-dir build/world/native --output-on-failure -R world_wire
```

`docs/protocol/fixtures/codec-original.{json,tsv}` 是选中版本的原件样本，记录 manifest 与规格 SHA-256。原 codec 样本不证明世界或UI通过；完整实际验证见 [迁移报告](../../reports/client-update-8dc46ade.md)。历史原件、规格和报告保留原 build 身份。
