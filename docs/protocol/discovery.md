# 当前 build 的服务发现与本地网络适配

适用于 `b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。以下是当前原件静态消费者和本地浏览器验收的兼容契约；没有把它当成原服服务端实现。原件 JS SHA-256 为 `6c48dd11aeedd5747fc9b90fb3927e2e43c92fb5b5f8eafb021e58274d541415`，Wasm 为 `5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633`。

## 当前原件的构造链

函数号来自当前原件的 WABT WAT，非历史 Wave 函数号。REA 保存的 Wasm 检查记录为 `ev_e75ad81091d5111ae532fc3489ac9c94dac24e24c4a704ee438f6cf0e3d9dd67`。可审查的定位片段和源身份见 [discovery-static.json](evidence/discovery-static.json)。WAT 是解码后的指令表示，不能称作原始 C++ 源码。

| 环节 | 当前原件定位 | 已恢复行为 |
| --- | --- | --- |
| 初始地图路由 | `f1682`，字符串内存 `119261`；`f925` | 初始 endpoint 为 `florrio-map-0`，复制到全局 `5118444`。其它 matrix 路由来自内嵌配置 |
| 部署后缀 | `f1951`，字符串内存 `81064` | 给选中的 endpoint 追加字面量 `-green`，然后调用发现；不是配置 JSON 自带后缀 |
| endpoint URL | `f1418` | `https://api.n.m28.io/endpoint/`（`119347`）+ endpoint + `/findEach/`（`119454`） |
| 发现解析回调 | `f1418` 的回调 vtable `4338600`，槽 `6465` → `f4097` | 根 `servers` 必须为 object；逐 region 读取 server object |
| 邀请/指定服务器 | JS `cp6.forceServerID` → Wasm 导出 `f5660` → 全局 `5118432` → `f1951` | 清空 endpoint/region 选择，保存 server ID，查询 `https://api.n.m28.io/server/`（`119404`）+ ID；没有主机/端口配置接口 |
| 指定服务器解析 | vtable `4338960`，槽 `6532` → `f4043` | 根对象直接含 `id`、`ipv4`，可含 `ipv6`；不是 `{servers:...}` |
| 成功选择回调 | vtable `4338024`，槽 `6366` → `f4040`；vtable `4338060`，槽 `6372` → `f4053` | HTTPS 页面使用 `id + .s.m28n.net`；HTTP 页面优先用 ipv4，否则用方括号括起 ipv6。当前原件的 HTTP 页面也仍然查询 HTTPS 发现 API |
| 游戏 socket | `f3996` | 依据 `4396730`（JS `location.protocol === 'https:'`）选择 `wss://` / `ws://`，拼上已选 address，再加 `:443`（`117768`） |
| 请求失败重试 | `f4040`/`f4053` | 失败设置退避 `(previous + 5) * 1.3`，上限 `120`；继续由原件连接状态机处理，不用自动 reload 掩盖失败 |

`cp6.forceServerID('localhost:8490')` 会把整段当成 server ID 查询 `/server/...`；它不能替代网络桥适配。

## region latency 连接

原件还有一条独立发现链，不能把它计作游戏连接泄漏：

1. `f4084` 取字符串 `latency`（`62309`），调用 `f1418`，形成 `/endpoint/latency/findEach/`。它不追加 `-green`。
2. `f4077` 按候选 region 的 `id` 连接 `ws(s)://<id>.s.m28n.net`，这条路径没有游戏连接的固定 `:443` 后缀。
3. 打开回调 vtable `4338780`、槽 `6499` → `f4068`，通过桥 `4402965` 发送一个字节 `00`。
4. 消息回调 vtable `4338816`、槽 `6505` → `f4071`：只处理非空且首字节为 `00` 的消息；未满计数时原样发回，计数完成后调用 `f1416` 选 region。此探测不使用游戏 codec。

本地主机对 `/world/socket/world-latency` 原样 echo 二进制消息并正常响应关闭。其来源独立记录为 latency，不能向它发送游戏握手。实际连接数、释放与时序由浏览器报告记录。

## 当前响应 schema 与 fixture

`f4097`/`f4043` 使用字符串类型标记 `3` 检查 `id` 与 `ipv4`；`ipv6` 如果存在也读字符串。对象字段顺序不参与协议。内嵌 region 顺序为 `vultr-miami`、`vultr-frankfurt`、`vultr-tokyo`。

```json
{"servers":{"vultr-miami":{"id":"world-map-0","ipv4":"127.0.0.1","ipv6":"::1"}}}
```

| fixture | 契约/消费者结果 |
| --- | --- |
| [map0.json](fixtures/discovery/map0.json) | 三个 region 指向同一个本地存档服务。上述 IP/ID 是本项目测试值 |
| [latency.json](fixtures/discovery/latency.json) | 三个 region 指向同一个本地 latency 服务 |
| [server-map0.json](fixtures/discovery/server-map0.json) | `/server/world-map-0` 的根对象 |
| [empty-regions.json](fixtures/discovery/empty-regions.json) | 合法空 servers；无匹配候选，不建立游戏 socket |
| [missing-servers.json](fixtures/discovery/missing-servers.json) | 缺少根 servers；原件 `f4097` 记录 `[m28n] FindServers no "servers" object` 并返回失败 |
| [missing-id.json](fixtures/discovery/missing-id.json) / [missing-ipv4.json](fixtures/discovery/missing-ipv4.json) | 该 region 缺必需字符串字段；`f4097` 跳过并输出 missing properties 日志 |
| [invalid-invite.json](fixtures/discovery/invalid-invite.json) | 本地未知 server ID 返回 HTTP 404，原件失败回调处理 |

静态消费者结果不是每条浏览器错误场景已通过的证明。浏览器实际执行项、截图及未执行项以 W1 报告为准。

## 本地宿主契约

这些 `/world/...` 路径完全由本项目定义，不是官方端点。`tools/client/discovery.mjs` 是它们的唯一响应实现。

| 原件 URL | 本地 URL/结果 |
| --- | --- |
| `https://api.n.m28.io/endpoint/florrio-map-0-green/findEach/` | 同源 `/world/discovery/endpoint/florrio-map-0-green/findEach/`；200 map0 fixture |
| `https://api.n.m28.io/endpoint/florrio-map-{1..9}-green/findEach/` | 同源相应路径；200 `{ "servers": {} }`，相应地图尚未接入 |
| `https://api.n.m28.io/endpoint/latency/findEach/` | 同源 `/world/discovery/endpoint/latency/findEach/`；200 latency fixture |
| `https://api.n.m28.io/server/world-map-0` | 同源 `/world/discovery/server/world-map-0`；200 根 server 对象 |
| `https://api.n.m28.io/server/<unknown>` | 同源对应路径；404 明确错误 |
| `ws://127.0.0.1:443/` | 当前 HTTP map0 fixture 的游戏 URL → 同源 `/world/socket/world-map-0` |
| `ws(s)://<id>.s.m28n.net/`，可带默认 `443` | 同源 `/world/socket/<id>`；宿主仅实现 `world-map-0` 与 `world-latency` |

适配不代理任意外部 URL，不固定原服 IP，不改游戏消息字节。HTTP 中未恢复的第三方 URL保持原值，由 CSP 阻止外连；未知 socket URL立即失败并记录 `socket-rejected`。当前本地 HTTP IP 映射仅对应 map0；后续多地图必须给地址/路由建立明确映射，不能将所有原服 IP 都转成 map0。

## 执行副本与审计

`tools/client/adapt.mjs` 的同步接口为 `adaptClient({source?}) → {source, audit}`。它先校验归档 JS 的字节数与 SHA-256，然后逐项要求恰好一次命中；错 build、修改过的 source 或桥位置变化都会拒绝。默认 CLI 输出 `build/runtime/client.js` 与其审计文件，绝不覆盖 reference。

只有两处替换：HTTP `z(h)` URL 交给 `__worldLocal.http`；WebSocket 的 `z(a)` URL 在 `new WebSocket` 之前交给 `__worldLocal.socket`。原件自己的 hostname 比较、事件监听、入队、内存复制、poll/send 以及 Wasm 均保留。精确原文、替换文、偏移、次数和派生哈希见 [client-adaptations.json](../client-adaptations.json)。伴随脚本 `web/local.js` 必须先加载。

本地脚本记录有界 `__worldNetworkLog`，并调用可选观察 hook `__worldObserve(event)`；它只记录路由，不回填响应或伪造 Ready。探针对 socket payload 的复制由独立观察层实现。

真实浏览器的 offline/empty 测试确认：原件在发现失败后继续显示 `Connecting...`，重复相同发现请求并退避；它没有立即绘制错误文案。本地页面壳在同一非 latency 发现路径第二次调用、且仍未构造游戏 socket 时显示 `Local world connection unavailable. Retrying discovery…`。这段文字只说明已观察到的发现重试，明确属于本地壳；不改 HTTP 结果、客户端状态或重试时序，也不刷新页面。构造游戏 socket 时清除该文字。`W1-discovery-failure` 同时检查原件未建立游戏 socket、请求仍只在本地，以及这段可见状态。

验证入口：`node --test tests/client-adapter.test.mjs`。其中直接执行从本次派生脚本截取的真实 `4401942` bridge，验证 hostname 检查不触发、原消息数组入队且 bytes 是同步副本；这仍需真实原客户端的 socket/browser 验收共同放行。
