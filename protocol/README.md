# 客户端协议版本层

`builds/*.json` 是codec、可靠key、双向命令、实体字段/组件/header、profile固定宽度和full布局的唯一版本定义。`data/client.json.build` 选择应用版本；录像解码按每段物理连接的build选择。

| 调用方 | 实现 | 版本入口 |
| --- | --- | --- |
| C++服务端 | `server/wire/` | `tools/protocol/generate.mjs`生成的`protocol.hpp` |
| JS适配与诊断 | `tools/client/protocol.mjs` | `tools/protocol/spec.mjs`加载并验证JSON |
| Python录像 | `tools/recording/versions.py` | 同一JSON的不可变BuildSpec |

现注册六个build：`b7216fcf`、`367f7f58`、`8446a535`、`4b854d78`、`c9b02d71`、**8dc46ade**，应用选择最后一个。文件名为完整hash前8位，与`reference/<前缀>/`对应；观测日期不是发布日期，同一天可有多次更新。服务端只接受选中build，历史规格保留用于旧录像。

## 编码边界

应用通过语义helper调用wire层，模拟层不包含协议头。`SparseEntity`统一排序字段并计算差分tag，调用处不依赖ID大小。`FullGeometry`按版本成员顺序写入；其他compound full需要独立有界读取器。

当前版typed `I`仍为ROTL17编码、ROTR17解码。原始组件mask、物理压缩长度、varuint和浮点数不旋转；历史未声明该变换的版本缺省0。原始字节工具`core/bytes.hpp`不承担应用语义。

本次transform的raw槽位虽不变，插值绑定已改变：X=field29/raw+12、Y=field32/raw+40，full为radius、flags、X、parent、angle、Y。当前minimal radius1+transform7的mask为65，只接受已审计的`[65]`。主名52/metadata51、attachment101/owner102按消费者分别映射。原件执行证据见`reference/8dc46ade/evidence/entity/`。

世界块为`deletionCount + reserved2 + deletedHandles + reserved2 + entityRecords + zeroHandle`，空块长9。删除前间隔由`snapshot_deletion_prefix_bytes`控制，本版从1增至2；删除后间隔由`snapshot_entity_prefix_bytes`控制，维持2。块外的`snapshot_trailer_bytes=2`仍独立。历史缺省在加载/生成时补齐，不重写旧JSON。

每条物理WebSocket独立维护codec状态，恢复逻辑会话也从新socket初始状态开始。可靠正文用版本key循环XOR；未知命令没有通用长度，保留opaque tail后停止。**warp_start=78是新版明确分支；旧版0别名失效**，新版0进入多字符串opaque路由。

`inventory/8dc46ade.json`登记原f2160的38个可达consumer：15 implemented、15 known-boundary、8 opaque。后两类不作为本地可发送命令。profile仍v12，扩展tag1..16+default，本地payload边界未变。

## 后续升级

1. 归档实际线上原件和HTTP时间/hash，保留所有历史版本。
2. 以原Wasm提取codec、key、命令、字段/组件/header、full顺序，再追踪消费者及执行样本确认语义。相同类型和raw offset不能替代消费链。
3. 新增build JSON，必要时扩展wire层和录像有界读取器。适配网络桥及只读observer布局，更新`data/client.json`后执行`npm run protocol:generate`。
4. 运行`protocol:check`、资源校验、单元、录像、原生测试，再以原客户端实际画面、输入、状态和网络联调。

构建会检查选中版本及生成绑定；无Node的原生构建仍检查build与源JSON SHA-256。证据索引和本次实际验收见[8dc46ade迁移报告](../reports/client-update-8dc46ade.md)。c9及更早报告保持其历史身份。
