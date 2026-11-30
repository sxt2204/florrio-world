# 当前构建的帧变换与原件对照

构建 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。本层只变换一个 WebSocket binary message 中的字节，不解释可靠命令、身份或世界实体。真实连接所用的收发函数在同一原件上通过原导出函数表重放，合法样本与 C++ 实现逐字节一致。

## 来源与调用链

原件 Wasm SHA-256 为 `5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633`。静态来源为 REA Evidence `ev_2575faec532ced60518d894d17f8e7546397abf236535f844e0860ec3f81e080`，原 WAT SHA-256 为 `054a6009322a9144f62c7bbd35edc00676ad674c1e7c9e3b782ee3fc3efb61b9`。

| 原件链 | 表槽 / 函数 | 已确认行为 |
| --- | --- | --- |
| `f3994` → 表分发 → `f3993` | 1523 | 发送前置换首字节并变换正文，参数 `inverse=0` |
| 收包桥 → `f3335` → 表分发 → `f5647` | 1524 | 接收后逆置换首字节并变换正文，参数 `inverse=1` |
| `f3993` → `f3446` → `f3595` → `f2480` | TX | opcode、四字节 key、正文 XOR |
| `f5647` → `f5310` → `f5470` → `f2480` | RX | opcode、四字节 key、正文 XOR |
| `f4013` | 连接对象构造 | 初始化 socket+120 的 TX 和 socket+124 的 RX 状态 |

原 codec 参数结构为 `{payloadPointer:i32, length:i32, statePointer:i32, inverse:u8}`，偏移依次为 0、4、8、12。状态区由两个 little-endian u32 组成，TX 在偏移 0，RX 在偏移 4。原件将两状态放在同一 socket 对象中，每个物理连接独立持有。

`f4013` 将 i64 `-56450606302232576` 写入 socket+116，其高 32 位就是初始 TX `4281823865`；随后将 i32 `-335594120` 写入 socket+124，即初始 RX `3959373176`。初始状态由当前构建恢复，没有引用 Wave 常量。

## 算法

PRNG 每次推进为 `state = (uint64(state) * 100129 + 854) % 2147483529`。固定置换表含 0..99，先用对应 seed 做从 99 到 1 的 Fisher–Yates，然后依下表顺序把保留 opcode 与其原下标交换，令这些 opcode 保持自身。

| 方向 | 表 seed | 固定位置交换顺序 | 原样通过的 opcode | 置换次数 |
| --- | --- | --- | --- | --- |
| C→S | 3314471798 | 3, 66, 64, 65, 67, 48 | 3, 48, 64, 65, 66, 67 | `next % 18 + 1` |
| S→C | 3636922487 | 0, 64, 4 | 0, 4, 64 | `next % 3 + 1` |

保留 opcode 连同正文原样通过，也不推进状态。其他合法 opcode 先推进状态取得置换次数，按方向应用置换或逆置换；再推进四次，各次结果低 8 位组成 `key[0..3]`。对正文下标 `i >= 1`，执行 `bytes[i] ^= key[i & 3]`。只有首字节参与置换。

本地 `Codec` 先验证输入，再提交新状态。空帧和首字节 >=100 在推进状态前抛出异常，由会话关闭连接。原件空帧是 no-op；>=100 未限制在 100 项置换表内，会读取表后内存并推进状态。fixture 保留其观察结果，但本地明确拒绝这一输入，不把越界内存值当协议。空帧与超范围 opcode 共 24 个观察样本；其余 476 个样本要求字节及两状态完全一致。

## 可重放证据

执行 `node tools/client/codec-probe.mjs` 会启动隔离的原版静态页，在 `Module.asm.ug` 上调用上述原函数。每个输入使用独立 `_malloc` 缓冲，按需串联同一测试链的双状态；返回值立即复制后释放缓冲。探针没有游戏 socket，没有注入身份、世界或 UI 状态。

探针覆盖四个函数分支，包括原发送/接收路径及其可调用的 inverse 分支；每分支覆盖 0..99 全 opcode、连续帧夹杂保留 opcode、长度 0/1/2/4/5/257/4097，以及 100/101/127/128/255 的观察。总计 500 个样本。

产物为 `fixtures/codec-original.json`（完整身份、输入/输出和前后状态）及其逐行镜像 `codec-original.tsv`（供原生测试读取）。失败报告写入 `reports/local/codec-probe/report.json`，不会覆盖已通过的 golden fixtures。此证据来自本地原件函数消费，不代表已捕获原服流量。

验证命令：

```sh
node --test tests/client-codec-fixture.test.mjs
cmake -S . -B build/world/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/world/native --parallel 4 --target world_wire_test
ctest --test-dir build/world/native --output-on-failure -R world_wire
```

原生测试还校验 varuint 的 7/14/28/32 位边界、截断与 overflow 后游标回滚、little-endian 整数/浮点、有限长度 NUL 字符串及其失败游标。它不把 reader/writer 自洽作为原件 codec 的唯一证据；实际比较输入来自上面的 Wasm golden samples。
