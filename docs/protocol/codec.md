# 当前构建的帧变换与原件对照

本文适用于 2026-12-07 观测的 build `c9b02d71bd011d0b9e33907249e177901f06351b`。观测时间不等同于官方发布日期。本层只变换一个 WebSocket binary message，不解释可靠命令、身份或实体。参数集中在 `protocol/builds/c9b02d71.json`，C++ 绑定生成为 `server/wire/protocol.hpp`。迁移前 `4b854d78` 的本文原字节保存在 `reference/c9b02d71/evidence/content-update/baseline-docs/docs/protocol/codec.md`；历史规格与原件继续保留。

## 原件与证据

原 Wasm 为 `reference/c9b02d71/client.wasm`，SHA-256 `e6378379734262f2f264a5174fb98682aad96ae79ee98b687af23cd353e4b079`。解压后 WAT SHA-256 为 `740b857ce9bad8edd2fc5bcbe0646b7b2db3e825d15c88c34121ede3be0444fb`，REA evidence 为 `ev_94f04204cf493e8fbb1ee1cd6f73fe051830011470e5b7d4a95b37d3849bff5d`。WAT 是解码表示，原 Wasm 字节负责证明身份。

本版发送与接收 wrapper 为 `f3953`、`f5462`，函数表槽仍为 1530、1531，函数表导出 `yg`，内存导出 `Nf`。独立探针及结果在 `reference/c9b02d71/evidence/protocol/protocol-codec-probe.mjs`、`protocol-codec-samples.json`。它使用原 allocator 和原函数表，每个 import 均设置为抛错，不运行 constructors、main、UI，也不建立网络连接。

探针参数结构为 `{payloadPointer:i32, length:i32, statePointer:i32, inverse:u8}`，偏移依次为 0、4、8、12。状态区含两个 little-endian u32：TX 在偏移0，RX在偏移4。每条物理 socket 各持一份状态，恢复逻辑会话也必须从新 socket 的初始状态开始。

## 当前参数与算法

```text
state = (uint64(state) * 106321 + 966) % 2147483513
```

| 方向 | 初始 state | 表 seed | 固定位置交换顺序 | 原样通过的 opcode | 置换次数 |
| --- | ---: | ---: | --- | --- | --- |
| C→S | 1556856457 | 589504390 | 3,66,64,65,67,48 | 3,48,64,65,66,67 | `next % 14 + 1` |
| S→C | 1234405768 | 911955079 | 0,64,4 | 0,4,64 | `next % 1 + 1`，恒为1 |

置换表包含0..99，先按方向 seed 执行99到1的 Fisher–Yates，再依上述顺序把每个保留 opcode 交换到自身下标。保留 opcode 连同正文原样通过，不推进状态。

其他合法帧先推进一次 PRNG 决定首字节置换次数，再按方向应用置换或逆置换。随后推进 **四次**，各次结果的低八位组成 `key[0..3]`；对原帧每个 `i >= 1` 执行 `bytes[i] ^= key[i % 4]`。每个合法非保留帧共推进 **五次** 状态。S→C 虽只置换一次，仍会执行用于取得次数的那一步 PRNG。

相对 `4b854d78`，PRNG、初始状态、置换 seed 均改变，C/S置换模数从7/3变为14/1，正文 key 从五字节变为四字节。只更换命令编号或保留旧的六步状态推进都会使连续帧失配。内层可靠正文另有256字节静态 XOR，见 [transport.md](transport.md)。

应用层固定宽度u32另有独立变换：本版 `fixedInteger.u32DecodeRotateRight=17`，发送时将逻辑值ROTL17后写为四字节little-endian，原件读取后ROTR17。实体句柄、引用字段和可靠命令中的typed `I`均遵循此规则；它在内层可靠XOR与本层帧codec之前完成。组件mask、帧边界、压缩长度及浮点数不套用此规则。范围与原件依据见 [transport.md](transport.md) 和 `reference/c9b02d71/evidence/protocol/fixed-integer-audit.json`。

本地 `Codec` 先验证输入再提交状态；空帧和首字节>=100在推进状态前被拒绝。原件的空帧 no-op 和越界查表结果仅作为原件观察保留，不能成为本地合法协议。

## 验证边界与复现

本版独立原件探针已有500个样本，其中476个符合本地输入策略，全部核对输出与前后状态；其余24个空帧/超范围样本只记录原件观察。覆盖四个函数分支、0..99全部opcode、含保留opcode的连续帧、短帧及4097字节正文。在476个合法样本中，440个输出与上一版不同。

```sh
node reference/c9b02d71/evidence/protocol/protocol-codec-probe.mjs
node tools/client/codec-probe.mjs
node --test tests/client-codec-fixture.test.mjs
ctest --test-dir build/world/native --output-on-failure -R world_wire
```

应用 fixture 位于 `docs/protocol/fixtures/codec-original.json` 和 `.tsv`，必须检查其中 build 身份后使用。本次应用测试及原客户端浏览器验收以 [迁移报告](../../reports/client-update-2026-12-07.md) 的实际结果为准；上述探针本身不证明账号、世界投影、恢复或原生UI通过。`reports/client-migration-4b854d78.*` 只记录历史版本。
