# florr.io build 8dc46ade

本快照在2026-12-07 **15:00:54.967（Asia/Shanghai）** 从公开首页确认，完整build为`8dc46ade67d906996cddb2913fa0dda2966e98be`。首页HTTP200与响应头保存在`evidence/client-update/homepage-response.json`；官方发布日期未知。相对本仓库此前的c9b02d71客户端进行迁移，未覆盖或重命名历史原件。

| 原件 | bytes | SHA-256 |
| --- | ---: | --- |
| client.wasm | 9,796,142 | `0c93a1070998824cdc0247f48668a9e05fb21f9280c298257db16b94a0af77bd` |
| client.js | 133,697 | `aa5ece31a8b8072023b11785f15ab5fe1308940692a2cbc56fb71d38d91838d1` |

公开静态资源的URL、请求时间、HTTP状态及原始字节身份见`evidence/content-update/static-responses.json`。JS保留原CRLF。`client-manifest.json`登记289个应用输入；根清单与`data/client.json`选择本快照。原始HTML为`index.remote.html`；JS/Wasm未加入界面，运行JS只做两处网络URL改写，审计见`docs/client-adaptations.json`。

`analysis/wasm-layout.json`记录362 imports、6,497个内部函数；WABT1.0.42验证通过。完整WAT为`evidence/protocol/new.wat.gz`，其解压后SHA-256为`734d8dd12bfcaa5833fee94a0cecec356041547ed7e89c64be3f779a544b133b`。REA完整结果归档在`evidence/client-update/rea-wasm-complete.json.gz`，evidence ID为`ev_9e61abc7182e71057ab4125aef60b4af8b4e440b58018d2de0dcd49eadf2f526`。

266个嵌入文件与c9逐字节相同，包括29张地图、tiles、语言和服务发现。原工具两次执行导出的118种花瓣、73种mob、96项天赋及Assembler占位结果也完全一致；不能据此推断官方服务端全部机制不变。比较见`evidence/content-update/content-comparison.json`。

协议事实在`protocol/builds/8dc46ade.json`：codec、256字节可靠key、双向命令、47实体字段与21组件重映射，header位与full坐标语义改变，删除前保留字节从1增为2，warp_start改为显式78。profile仍v12，应用typed u32仍ROTR17解码。

- `evidence/codec/`：原codec事实及精确指令。
- `evidence/commands/`：命令/transport/profile审计及原函数执行。
- `evidence/entity/`：字段、组件、边界、实际轴向消费者和八组原Wasm样本。
- `evidence/runtime/`：只读诊断布局、渲染/等级工具及运行时审计。
- `evidence/client-update/`：迁移前文档、整合脚本和比较记录。

实际验证、已知边界和可复现命令见[迁移报告](../../reports/client-update-8dc46ade.md)。字体与其他游戏资源保留原许可。
