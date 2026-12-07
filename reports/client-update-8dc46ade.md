# 客户端迁移：c9b02d71 → 8dc46ade

当前应用已迁移至 `8dc46ade67d906996cddb2913fa0dda2966e98be`，此前选择的是 `c9b02d71bd011d0b9e33907249e177901f06351b`。本次于 **2026-12-07 15:00:54.967（Asia/Shanghai）** 从公开首页 HTTP200 确认线上 build，官方发布日期未知。原始响应见 [homepage-response.json](../reference/8dc46ade/evidence/client-update/homepage-response.json)。本报告描述工作区结果，未提交或部署。

## 原件与内容比较

| 原件 | c9b02d71 bytes | 8dc46ade bytes | 新版 SHA-256 |
| --- | ---: | ---: | --- |
| Wasm | 9,772,706 | 9,796,142 | `0c93a1070998824cdc0247f48668a9e05fb21f9280c298257db16b94a0af77bd` |
| JS | 133,698 | 133,697 | `aa5ece31a8b8072023b11785f15ab5fe1308940692a2cbc56fb71d38d91838d1` |

原始 JS 保留 CRLF。289 项应用输入与根清单、build 清单、`data/client.json` 一致，清单 SHA-256 为 `ed0841dc97cb69cda43daa7de6ee270ad0f70feb43e6c3c3e99dc35c594957e1`。Wasm 验证通过，含362个 imports、6,497个内部函数；解压 WAT SHA-256 为 `734d8dd12bfcaa5833fee94a0cecec356041547ed7e89c64be3f779a544b133b`。REA 完整结果保存在 `reference/8dc46ade/evidence/client-update/rea-wasm-complete.json.gz`，evidence ID为 `ev_9e61abc7182e71057ab4125aef60b4af8b4e440b58018d2de0dcd49eadf2f526`。

266 个嵌入文件逐字节相同，包括29张地图、tiles、语言和服务发现数据。原工具两次执行导出的118种花瓣、73种mob、96项天赋及Assembler占位结果也逐字节相同。目录与地图编译产物更新了来源记录；这些比较不证明官方服务端算法全部未变。详见 [content-comparison.json](../reference/8dc46ade/evidence/content-update/content-comparison.json)。

## 通讯协议变化

协议事实已集中到 [protocol/builds/8dc46ade.json](../protocol/builds/8dc46ade.json)，生成 C++ 绑定、JS 工具和 Python 录制解析器共同使用。旧版协议文件保留；现注册6个历史及当前build。完整比较与证据索引见 [protocol-summary.json](../reference/8dc46ade/evidence/protocol/protocol-summary.json) 和 [JSON报告](client-update-8dc46ade.json)。

codec 的状态、置换及轮数参数改变：

| 参数 | c9b02d71 | 8dc46ade |
| --- | ---: | ---: |
| `multiplier` | 106321 | 78844 |
| `increment` | 966 | 469 |
| `modulus` | 2147483513 | 2147483584 |
| `client_tx_initial` | 1556856457 | 1478854210 |
| `client_rx_initial` | 1234405768 | 1156403521 |
| `client_permutation_seed` | 589504390 | 511502143 |
| `server_permutation_seed` | 911955079 | 833952832 |
| `client_rounds_modulus` | 14 | 3 |
| `server_rounds_modulus` | 1 | 2 |
| `body_key_bytes` | 4 | 5 |

非保留帧每次推进6次状态，旧版为5次。保留 opcode 及其固定置换顺序未变。256字节可靠流 key 已替换，新 key SHA-256 为 `cbe01bd5dbab289d100292a733c11516e0db9c36465f852302f8d59befac6c4c`，原始内存地址4416336。原codec执行与真实浏览器各保留500个观察；476个接受样本的输出和状态均通过独立模型核对，其中440个输出相对旧版改变。证据见 [codec原始夹具](../docs/protocol/fixtures/codec-original.json)。

28个已命名客户端命令、15个服务端命令的 opcode 全部重映射，包括初始化、输入、装备、合成、天赋、地图选择、昵称、聊天和Passkey。外层 hello/resume/token/world/reliable/ACK/disconnect opcode 未变。应用 typed-u32 继续采用编码ROTL17、解码ROTR17；原始组件mask、物理长度、浮点位模式与varuint不旋转。

`warp_start` 必须发送新版显式分支 **78**，`warp_end` 为20。旧版别名0在新版进入不透明的多字符串默认分支：原函数对填充样本消费14字节，而78只消费1字节，继续沿用0会破坏后续命令边界。原函数已验证15个应用命令、15和288条连续命令流、30个额外边界样本、6个默认/转场样本、5个u32写入样本，以及1476字节完整profile。命令探针采用skip-effects模式验证读取边界；实际应用效果由浏览器回归另行覆盖。

profile仍为v12，inventory/XP/进度/天赋/gallery/hasPasskey的本地生成结构保持一致。原始扩展读取器仍为tag1至16加default；没有新增tag17的证据。原生命令清单共38个分支：15个已实现、15个边界已知、8个不透明，见 [inventory](../protocol/inventory/8dc46ade.json)。

## 实体与世界快照

47个命名字段中45个ID变化，21个组件中20个ID变化。header也必须按本build解释：

| header参数 | c9b02d71 | 8dc46ade |
| --- | ---: | ---: |
| `xor_mask` | 243 | 237 |
| `full` | 32 | 32 |
| `arriving` | 64 | 64 |
| `skip_component_list` | 1 | 8 |
| `component_bitmask` | 8 | 4 |
| `extended` | 4 | 16 |

最小完整实体使用组件 `[1,7]`、raw mask65，几何body顺序为 `radius:f32, flags:u8, X:f32, parent:typed-u32, angle:u16, Y:f32`。旧版是Y在前、X在后。原transform的raw槽偏移未变，但插值目标交换：field29/raw+12现在进入X目标+160及world+360；field32/raw+40进入Y目标+176及world+368。已追到原 `f2594 → f454 → f1496` 消费者并执行验证。相机仍独立使用X55/Y63，不随transform换轴。证据见 [axis-audit.json](../reference/8dc46ade/evidence/entity/axis-audit.json)。

昵称显示也改变了字符串角色：**field52 / name+24 为显示名，field51 / name+12 为metadata**。原f1276执行、f1968跟随玩家HUD、f1574至f4788文本缓存共同证明该映射。四账户昵称专项已通过，见 [name-audit.json](../reference/8dc46ade/evidence/entity/name-audit.json)。

快照删除计数后的保留区由1字节增为2字节；删除handle后的2字节和block外的2字节trailer保持各自独立：

```text
blockBytes 内：deletionCount + reserved[2] + deletedHandles
             + reserved[2] + entityRecords + zeroHandle
blockBytes 外：trailer[2] + tick+1 + embeddedCommands
              + commandTerminator(0) + skip[2] + varuint(0)
```

空实体block因此为9字节。服务端发布器与Python录制解析器都按版本读取此长度，历史默认值仍为1。八组原Wasm场景覆盖full几何/parent、非零删除与不同padding、稀疏组件、47个命名字段、clock双目的地、raw mask与跳过列表、原生轴向和HUD名称消费者。见 [world-runtime-samples.json](../reference/8dc46ade/evidence/entity/world-runtime-samples.json)。

field46为推进的毫秒值，写入ECS owner+24；原f2160从同一owner取值，在Target Dummy统计中用累计伤害除以`(current-start)/1000`，已保留完整消费者链。field48写owner+48，对应Unix秒消费者。这证明Dummy DPS的毫秒单位，未证明field46的绝对纪元或向动画时钟的传递。见 [clock-audit.json](../reference/8dc46ade/evidence/runtime/clock-audit.json)。

## 应用适配与验证

应用继续运行原始Wasm，JS只保留两处网络URL适配；原client未新增画面。来源审计见 [client-adaptations.json](../docs/client-adaptations.json)。只读工具布局同步迁移并核对32个globals、11个实体指针、31个字段目的地和7个collection。标题阶段观察器等待原生world初始化后再读ECS，避免把零指针附近的静态内存当作实体集合。

| 验证 | 结果 | 证据 |
| --- | ---: | --- |
| Release构建 | world_host成功 | [build log](local/client-recheck-2026-12-07/8dc-final-build.log) |
| C++ CTest | 25/25 | [native log](local/client-recheck-2026-12-07/8dc-native-final.log) |
| JS单元测试 | 43/43 | [unit log](local/client-recheck-2026-12-07/8dc-unit-final.log) |
| 录制解析测试 | 91/91 | [recording log](local/client-recheck-2026-12-07/8dc-recording-final.log) |
| 地图测试 | 11/11 | [map log](local/client-recheck-2026-12-07/8dc-map-tests.log) |
| 原client浏览器全套 | 43/43 | [browser report](local/client-update-8dc46ade/browser/report.json) |
| 昵称 / 表情 / 穿戴 | 4账户 / 10状态 / 7样本 | [name](local/client-update-8dc46ade/name/report.json)、[faces](local/client-update-8dc46ade/faces-runtime/report.json)、[wearables](local/client-update-8dc46ade/wearables/report.json) |
| 装备与合成 / 天赋与重置 | 通过 | [economy](local/client-update-8dc46ade/economy/report.json)、[talents](local/client-update-8dc46ade/talents/report.json) |
| Passkey持久化与登录 | 12/12 | [passkey report](local/client-update-8dc46ade/passkey/report.json) |
| 原等级与XP边界 | 56组基础属性 / 200阈值 / 398边界 | [level stats](../reference/8dc46ade/evidence/runtime/player-level-stats.json) |
| 原Fly渲染 | 45组合 | [fly render](../reference/8dc46ade/evidence/runtime/fly-render.json) |
| 原件 / catalog / 生成绑定 | 289项通过 / 当前 / 当前 | `verify:reference`、`catalog:check`、`protocol:check` |

浏览器全套覆盖8张已启用地图：`training_grounds, garden, desert, ocean, jungle, ant_hell, sewers, factory`，另覆盖转场、重连、战斗投影、gallery、聊天、持久化与错误build拒绝等。全套在轴向修正后运行；最终名称修正后，四账户昵称测试、native与unit再次通过。最终clock证据补充只改变注释/元数据，已重生成绑定并重新通过43项unit及协议/资源/catalog校验。

可复现核心命令：

```sh
npm run protocol:check
npm run verify:reference
npm run catalog:check
npm run build
ctest --test-dir build/world/native --output-on-failure
npm run test:unit
npm run test:recording
npm run test:maps
node tools/client/browser-test.mjs --case '*' --output reports/local/client-update-8dc46ade/browser
```

初始轴向失败、HUD名称失败及Passkey测试两次失败均保留在 `reports/local/client-update-8dc46ade/` 对应归档目录。Passkey的严格持久化比较最初被偶发战斗增加1XP干扰；测试现在在真实Ready后请求既有empty fixture并等待清场，仍保持严格比较，生产玩法未为此改变。完整原因与归档路径见JSON报告。

`reports/local/codec-probe/report.json`保留浏览器采集时的spec哈希；规范codec夹具保留同一500个观察并登记最终证据元数据哈希，codec字节和状态未变。所有原件、历史协议和旧报告均保留。`reference/*/evidence/`及`reports/local/`继续遵循仓库原有忽略规则，本次未修改规则或强制暂存这些目录。

## 已知边界

- 8个原生命令分支仍不透明，服务端不会生成这些未还原命令。
- 只接受执行验证过的最小full mask65；其他复合full结构需要独立审计。
- field46的绝对纪元与动画时钟传递未被本次消费者链证明。
- 客户端内容相同和兼容回归通过，不能证明官方服务端的任意玩法算法相同。
