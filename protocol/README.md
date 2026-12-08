# 客户端协议版本层

`builds/*.json` 是codec、可靠key、双向命令、实体字段/组件/header、profile固定宽度和full布局的唯一版本定义。`data/client.json.build` 选择应用版本；录像解码按每段物理连接的build选择。

| 调用方 | 实现 | 版本入口 |
| --- | --- | --- |
| C++服务端 | `server/wire/` | `tools/protocol/generate.mjs`生成的`protocol.hpp` |
| JS适配与诊断 | `tools/client/protocol.mjs` | `tools/protocol/spec.mjs`加载并验证JSON |
| Python录像 | `tools/recording/versions.py` | 同一JSON的不可变BuildSpec |

现注册七个build：`b7216fcf`、`367f7f58`、`8446a535`、`4b854d78`、`c9b02d71`、`8dc46ade`、**52618cae**，应用选择最后一个。文件名为完整hash前8位，与`reference/<前缀>/`对应；观测日期不是发布日期，同一天可有多次更新。服务端只接受选中build，历史规格保留用于旧录像。

## 编码边界

应用通过语义helper调用wire层，模拟层不包含协议头。`SparseEntity`统一排序字段并计算差分tag，调用处不依赖ID大小。`FullGeometry`按版本成员顺序写入；其他compound full需要独立有界读取器。

当前版typed `I`仍为ROTL17编码、ROTR17解码。原始组件mask、物理压缩长度、varuint和浮点数不旋转；历史未声明该变换的版本缺省0。原始字节工具`core/bytes.hpp`不承担应用语义。

本版transform为X=field29/raw+12、Y=field30/raw+16（上一版Y位于raw+40）；full线序改为flags、radius、X、Y、parent、angle；minimal radius4+transform7的mask为72，只接受已审计的`[72]`。主名58/metadata59、attachment100/owner101按消费者分别映射，时钟Unix92/monotonic94亦按本版消费者确认；其余字段验收列在迁移报告中。原件执行证据见`reference/52618cae/evidence/entity/`。

世界块为`deletionCount + reserved1 + deletedHandles + reserved1 + entityRecords + zeroHandle`，空块长7。删除前后间隔分别由`snapshot_deletion_prefix_bytes`与`snapshot_entity_prefix_bytes`控制，本版均为1（上一版为2）；块外的`snapshot_trailer_bytes=2`仍独立。历史缺省在加载/生成时补齐，不重写旧JSON。

每条物理WebSocket独立维护codec状态，恢复逻辑会话也从新socket初始状态开始。可靠正文用版本key循环XOR；未知命令没有通用长度，保留opaque tail后停止。**warp_start=10是本版明确分支；上一版78的0别名同样失效**，本版default分支整体改写为不读取字符串的独立分支。

`inventory/52618cae.json`登记原f2418的37条显式分支、60个不可达id与default分支：15项登记为本版实现，其余作为known-boundary/opaque保留边界，不作为本地可发送命令。profile仍v12，扩展tag1..16+default，本地payload边界未变。

## 后续升级

1. 归档实际线上原件和HTTP时间/hash，保留所有历史版本。
2. 以原Wasm提取codec、key、命令、字段/组件/header、full顺序，再追踪消费者及执行样本确认语义。相同类型和raw offset不能替代消费链。
3. 新增build JSON，必要时扩展wire层和录像有界读取器。适配网络桥及只读observer布局，更新`data/client.json`后执行`npm run protocol:generate`。
4. 运行`protocol:check`、资源校验、单元、录像、原生测试，再以原客户端实际画面、输入、状态和网络联调。

构建会检查选中版本及生成绑定；无Node的原生构建仍检查build与源JSON SHA-256。证据索引和本次实际验收见[52618cae迁移报告](../reports/client-update-52618cae.md)。8dc46ade、c9及更早报告保持其历史身份。
