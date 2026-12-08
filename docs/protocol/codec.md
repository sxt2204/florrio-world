# 当前构建的帧变换与原件对照

本文适用于 2026-12-07 17:54:39（Asia/Shanghai）抓取的 build `52618caec8c835bda88ce34c17aa6214ef3f7f84`，官方发布日期未知；抓取时 florr.io 首页返回 Cloudflare 403 challenge，因此**没有**证明该 build 仍是在线版本。参数唯一来源是 `protocol/builds/52618cae.json`，当前选择由 `data/client.json` 决定。上一版文档原字节保存在 `reference/52618cae/evidence/client-update/baseline-docs/`。

原 Wasm 为 `reference/52618cae/client.wasm`，SHA-256 为 `049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`。WABT 1.0.42 解码 WAT 的 SHA-256 为 `0361364933d2619569c106bb68c18b1e54d78359f4edbe75440b8b362d1535f5`。

原发送/接收 wrapper 为 `f5109`、`f6972`，导出表 `yg` 的槽位为 **1120/1121**，内存导出仍为 `Nf`（allocator `Qf`、release `Pf`、constructors `Of`）。两个槽位在独立探针中按方向验证：槽位 1120 在 flag=0 时把 `[5,17,34,51,68]` 变为 `63aacab1cd`，与本文模型逐字节一致；槽位 1121 只推进 RX 状态。来源、精确指令及内存中的可靠密钥（地址 443584）见 `reference/52618cae/evidence/codec/codec-facts.json`。独立原函数表执行探针在 `reference/52618cae/evidence/codec/protocol-codec-probe.mjs`，只调用原 allocator 与 codec，所有 host imports 均抛错，不运行 constructors、main、UI 或网络。

## 算法

```text
next(state) = (uint64(state) * 103225 + 910) % 2147483521
```

| 方向 | 初始状态 | 置换 seed | 保留位置交换顺序 | 原样通过的 opcode | 置换次数 |
| --- | ---: | ---: | --- | --- | --- |
| C→S | 3714022529 | 2746670462 | 3,66,64,65,67,48 | 3,48,64,65,66,67 | next % 6 + 1 |
| S→C | 3391571840 | 3069121151 | 0,64,4 | 0,4,64 | next % 2 + 1 |

置换表含0..99，先按 seed 做99到1的 Fisher–Yates，再依顺序把保留 opcode 交换到自身下标。保留帧连同正文原样通过，不推进状态。

其他合法帧先推进一次状态决定置换次数，再推进 **四次**，结果低八位组成 `key[0..3]`；每个 `i>=1` 执行 `bytes[i] ^= key[i%4]`。每个非保留帧总共推进 **五次**。原 client wrapper 中的 `(next%6+1)&7` 和 server wrapper 中的 `(next&1)+1` 分别等价于表中表达式。

每个物理 WebSocket 都持有独立 TX/RX 状态，包括恢复逻辑会话时新建的 socket。必须按实际发送顺序编码；不能编码后重新排序帧。

相对 `8dc46ade`，PRNG 常量、初始状态和两个置换 seed 全变，置换模数3/2→6/2，正文 key5→4字节，状态推进6→5次，wrapper 全局序号 4221/5635→5109/6972。内层可靠正文另有256字节静态 XOR，见 [transport.md](transport.md)。应用层 typed `I` 仍为逻辑值 ROTL17 后写 little-endian，原件读后 ROTR17；原始组件mask、物理长度、varuint和浮点数不旋转。

## 验证

原函数独立观察500例，其中476例符合本地输入策略，全部核对输出和前后状态。范围含客户端与服务器 wrapper、全部0..99 opcode、保留帧与连续帧、短帧及4097字节正文。空帧和opcode>=100的24例仅保留原件观察，本地在推进状态前拒绝。

```sh
node reference/52618cae/evidence/codec/protocol-codec-probe.mjs
node tools/client/codec-probe.mjs
node --test tests/client-codec-fixture.test.mjs
ctest --test-dir build/world/native --output-on-failure -R world_wire
```

`docs/protocol/fixtures/codec-original.{json,tsv}` 是选中版本的原件样本，记录 manifest 与规格 SHA-256。原 codec 样本不证明世界或UI通过；完整实际验证见 [迁移报告](../../reports/client-update-52618cae.md)。历史原件、规格和报告保留原 build 身份。
