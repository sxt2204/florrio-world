# florr.io build 52618cae

完整 build：`52618caec8c835bda88ce34c17aa6214ef3f7f84`。静态资源抓取时间（UTC）：`2026-12-07T09:54:39.642+00:00`；官方发布日期未知。

原件、来源 URL、HTTP 响应、大小及 SHA-256 见 [download.json](download.json)。原始 JS 133,694 bytes，Wasm 10,085,026 bytes；JS 的 CRLF 与全部原件字节保持不变。

应用已选择此 build，[client-manifest.json](client-manifest.json) 登记 289 项固定输入。`embedded/` 的 266 项资源包含 29 份地图；其中 259 项与 8dc46ade 相同，七种语言的 `ui.txt` 新增断线原因文案。`exports/` 的 118 种 petals、73 种 mobs、96 项 talents 和 Assembler 占位输出与上一版逐字节相同。

协议 codec、可靠 key、双向命令、47 个字段、21 个组件、实体头与 full 几何顺序已独立迁移；profile 仍为 v12。只读内存布局、原函数执行与浏览器验收记录位于 `evidence/` 和 `reports/local/`，完整结果与明确边界见 [迁移报告](../../reports/client-update-52618cae.md)。历史快照和旧录像保持各自身份。

本次首页抓取返回 Cloudflare 403 challenge，原响应保存在 `evidence/client-update/homepage-response.json`。可下载的静态 build 与抓取时间不能证明它仍是线上最新版本，官方发布日期也未知。

复现步骤见仓库 [CLIENT-UPDATE.md](../CLIENT-UPDATE.md)。应用使用原 Wasm 和原生 UI，仅改写已审计的 JS 网络 URL 桥。
