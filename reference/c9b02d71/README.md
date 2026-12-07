# 原始客户端快照 c9b02d71

本目录冻结 `c9b02d71bd011d0b9e33907249e177901f06351b` 的官方原始资源。
官网原始 HTTP 页面观测于 **2026-12-07 12:44:38（Asia/Shanghai）**；
这是观测时间，官方发布日期未知。上一应用版本为 `4b854d78`。

| 原件 | bytes | SHA-256 |
| --- | ---: | --- |
| client.js | 133698 | `d3a7f7633907b6e86a19f1c36924ce6c4d106b8497cf7180b888ae956d3cacc2` |
| client.wasm | 9772706 | `e6378379734262f2f264a5174fb98682aad96ae79ee98b687af23cd353e4b079` |

`index.remote.html` 是浏览器收到的原始 HTTP 响应体，未用 DOM 序列化替代。
首页响应与 build 观察记录在 `evidence/client-update/`；9 项 JS/Wasm、字体、图标和
PWA manifest 的独立 HTTPS 采集记录在 `evidence/content-update/static-responses.json`。
字体与上一版逐字节相同，字体许可证从该原始快照继承。原 JS/Wasm 保持原始字节；
应用所用派生 JS 的本地网络转接由仓库适配器单独产生。

## 内容提取与差异

`analysis/` 记录原 Wasm 的静态段、JS 桥及内嵌资源索引；`embedded/` 含已验证地址与
长度的 266 项原始资源。`exports/` 由原 JS 的 utility export 绑定定位原函数，
在显式提供的空存储、英文环境下执行原 Wasm constructors 和 utility exports，
每项执行两遍核对。未运行 `_main`，未连接官方账户或游戏服务。
导出方法、原绑定、原字节身份和执行限制见 `exports/provenance.json`。

与 `4b854d78` 的逐项结果及复现脚本在 `evidence/content-update/`：

- 29 张地图、tiles 与服务发现 `m28n.json` 均逐字节相同。
- 118 个花瓣导出仅 Air（ID 48）rarity 8/Eternal 的 tooltip 新增无参数 `AirAura`，
  其 rarity 9 空记录沿用原继承规则；花朵半径数值保持不变。
- 73 个怪物、96 个天赋导出逐字节相同。Assembler 导出仍是占位字符串。
- 15 个本地化文件变化：七种语言的鼠标/触摸教程和 AirAura 说明，另有日文 UI 文本调整。

新增 AirAura 文本说明“影响周围的花朵”，没有给出范围、叠加、目标或服务端实现。
这些导出证明客户端展示信息与数据身份，不能单独证明官方服务端完整机制。
`evidence/content-update/air-aura-audit.json` 保留该键的原 Wasm 地址、直接引用与
tooltip 函数摘录，以及现有实现和早于本次更新的维基资料的适用范围。

## 复现与验收入口

从仓库根目录运行：

```sh
python3 tools/client/inspect_client.py --snapshot reference/c9b02d71
node reference/c9b02d71/evidence/content-update/export-catalog.mjs
python3 reference/c9b02d71/evidence/content-update/compare-content.py
python3 reference/c9b02d71/evidence/content-update/audit-air-aura.py
python3 reference/c9b02d71/evidence/content-update/build-manifest.py
```

`client-manifest.json` 校验所需原始静态资源、内嵌资源、导出与基础索引共 289 项。
它不纳入仍在调查中追加的协议/诊断报告或大体积 REA 证据，避免把可变调查输出当作原件。
REA 的独立静态验证保存在 `evidence/client-update/rea-complete.json.gz`；
协议证据在 `evidence/protocol/`。当前应用的迁移和实际验收以仓库总报告
[`reports/client-update-2026-12-07.md`](../../reports/client-update-2026-12-07.md) 为准。
