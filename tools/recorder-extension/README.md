# florr.io 本地研究录制器

这是可以直接加载的 Chrome / Chromium Manifest V3 扩展，用于在**原版在线 florr.io** 中采集服务端重建所需的证据。最低 Chrome 125。无需构建，不改动仓库里的原客户端，也不会在游戏画面上绘制 UI。

## 安装与录制

1. 打开 `chrome://extensions`，启用「开发者模式」。
2. 点击「加载已解压的扩展程序」，选择本目录 `tools/recorder-extension`。
3. 打开 `https://florr.io/`，从工具栏打开扩展。也可进入扩展详情的「扩展程序选项」，使用独立管理页。
   勾选「打开新的游戏标签页时自动录制」后，后续新打开的游戏标签页会自动启用采集并刷新一次；默认关闭。手动停止后不会在同一标签页里立即自动重启。
4. 选择游戏标签页、帧率和码率，点击「开始录制并刷新游戏」。**会刷新该标签页**；调试器先启用，再刷新，因此新页面的启动握手和首包也在采集范围内。
5. 正常操作游戏。可以在扩展中添加「进入 Garden」「换花瓣」「死亡重生」等场景标记。
6. 点击「停止并保存」，等待最后的视频分块写入。再点击「导出 TAR」，选择本地文件位置。长录制建议使用独立管理页导出，避免关闭弹窗中断导出。
7. 导出后可以删除扩展中的本地副本。

所有已提交数据保存在**扩展来源自己的 IndexedDB**，与 florr.io 的站点存储隔离。关闭弹窗不会停止录制，也不会丢弃已经保存的数据。扩展没有上传接口，没有远端存储，也不会向游戏发送额外的协议消息。卸载扩展或清理扩展数据会删除这些本地副本，需要长期保留时先导出。

## 采集内容

- WebSocket：使用 `chrome.debugger` 的 CDP Network 域，记录创建、握手请求/响应、双向数据帧、错误和关闭事件。保留 CDP 原始字段，包括 URL、握手头、opcode、mask、载荷和时间戳。
- Worker / iframe：递归启用子目标的 Network 观察。新 Worker 在观察器装好前短暂停留，随后恢复运行，避免 Worker 首包先于观察器；这可能略微影响启动时序。范围是 Chrome 为该标签页暴露并关联的子目标，不能承诺观察其他标签页或独立后台目标。
- 发送端补充：在主页面及关联 Worker 的原生 `WebSocket.send` 上增加只读观察，保留应用实际提交的文本/二进制字节，原生发送仍同步执行一次。本机 Chrome 158 的 `Network.webSocketFrameSent` 对 Blob 发送返回空载荷，实际服务器却收到了数据，因此必须同时保留这一独立证据；不把补充值伪装成 CDP 原始载荷。
- Canvas：对匹配页面 DOM 中所有非零尺寸的 Canvas 使用原生 `captureStream` 和 `MediaRecorder` 录制 WebM。默认 30 fps / 6 Mbps，可选 15/60 fps。记录画布尺寸、页面来源、视频起止、分块时间、可见性变化。尺寸变化时切段，每 30 秒也独立切段，限制异常退出对长视频的影响。
- 标记：用户输入的场景描述与网络、视频使用同一录制会话保存。

视频按约一秒的 MediaRecorder 数据块输出，再拆为不大于 256 KiB 的消息写入 IndexedDB；网络事件批量写入。事件、视频分块、计数和视频清单在同一事务中提交。停止时等待每个文档的最终视频块落库，再关闭会话。待写队列超过 64 MiB 或写入失败时报告错误，网络采集停止，不会继续显示为完整成功。

## 导出格式

`.tar` 是不压缩的标准 USTAR，可以用 `tar -xf recording.tar -C output` 解包：

```text
metadata.json                会话、配置、统计和各段视频清单
events.ndjson                所有事件，每行一个 JSON
FORMAT.txt                   随包携带的格式说明
canvas/<videoId>.webm         各独立视频段
```

导出通过 File System Access API 流式写入选定文件；网络事件分页读取，视频按块读取，不需要将整份长录制放入内存。导出仅允许已经结束的会话。大于 USTAR 单文件上限（约 8 GiB）的单个日志会明确报错，可分多次录制。

`metadata.json` 中：

- `format`：`florrio-recording-v1`。
- `startedAt` / `stoppedAt`：Unix 毫秒。
- `status`：`stopped` 正常停止；`interrupted` 为关闭标签、离开游戏、调试器断开或异常退出；`error` 为采集/写入失败。
- `videos[videoId]`：`file`、`mimeType`、`width` / `height`、`wallTimeMs`、`stoppedAt`、`chunks`、`bytes`、`complete`。`complete: false` 的视频未完成收尾，仍导出已保存的字节，可能可以部分播放。

`events.ndjson` 中每条事件均有 `sequence`、`sessionId`、`kind`、`receivedAt` 和 `relativeMs`。`sequence` 表示扩展接收/提交顺序，不表示来自多个进程的严格因果顺序。

网络事件示意：

```json
{"kind":"websocket","method":"Network.webSocketFrameReceived","target":"page","connection":"page:123.4","direction":"server-to-client","encoding":"base64","byteLength":4,"params":{"requestId":"123.4","timestamp":12345.67,"response":{"opcode":2,"mask":false,"payloadData":"AH+A/w=="}}}
```

示意中省略公共字段。`params` 保留原始 CDP 事件；载荷在 `params.response.payloadData` 中：

- opcode 1：`encoding: "utf8"`，原始文本，不做协议解码。
- 其他 opcode：`encoding: "base64"`，解码即可得到 CDP 暴露的应用层字节；不是十六进制字符串。
- `connection = target + ":" + requestId`，避免不同 Worker 出现相同 `requestId` 时混淆。

`websocket-api-open` / `websocket-api-send` 是发送 API 层的独立证据。`websocket-api-send.payloadData` **始终是 base64**，包括文本的 UTF-8 字节。按 `target + executionContextId + apiSocketId + sendOrdinal` 分组，按 `part` 排序并连接解码后的片段，得到完整发送内容。`parts`、`totalByteLength` 可以用于校验完整性；`dataType` 标明 `Blob`、`string`、`Uint8Array` 等原始参数类型。通过 `url`、连接创建顺序、发送序号和时间与 CDP 事件关联；两个来源的连接 ID 不是同一个命名空间。

API 记录同时保存调用后的 `readyState` 和 `bufferedAmount`。它表示应用调用了发送方法，不代表服务器已收到；应与 CDP 帧和回包交叉验证，尤其注意对已经关闭的 Socket 的发送尝试。

**分析客户端到服务器的实际载荷时，优先读取 API 层字节并以 CDP 事件交叉验证。** 单独读取 CDP 出站 Blob 记录可能得到空值。API 观察器与页面共享运行环境，页面可以干预它；不能把本扩展当作防篡改审计工具。

例如，提取所有二进制帧用于后续解码：

```python
import base64, json

with open("output/events.ndjson", encoding="utf-8") as f:
    for line in f:
        event = json.loads(line)
        if event.get("kind") == "websocket" and event.get("encoding") == "base64":
            payload = base64.b64decode(event["params"]["response"]["payloadData"])
            print(event["connection"], event["direction"], payload.hex())
```

## 对齐网络和画面

- `receivedAt`：扩展收到事件时的 Unix 毫秒；网络事件的 `relativeMs` 是它减去会话起点。
- 视频事件的 `wallTimeMs`：页面 `performance.timeOrigin + performance.now()`；其 `relativeMs` 使用这个值减去会话起点。`canvas-start` 是调用录制 API 前的时间，不保证恰好是首个编码帧的时间。
- CDP `params.timestamp` 是单调时钟秒数，**不能直接当作 Unix 时间**。同一目标中握手请求事件同时携带 `wallTime` 和 `timestamp`，可计算 `epochMs = (frame.timestamp - handshake.timestamp + handshake.wallTime) * 1000`。先按 `target` 和 `connection` 关联，再使用该映射。
- `canvas-chunk` 的 `timecode` 保留浏览器 BlobEvent 时间码；它和 `wallTimeMs` 都可以用于辅助对齐。分块回调间隔可能超过一秒，不能把块序号当作精确秒数。
- 视频可以在播放器中观看；取帧可使用 `ffmpeg -i canvas/<videoId>.webm frame-%06d.png`。结合 `marker`、握手映射、画面和协议包验证同一玩法过程。

## 完整性与边界

- 这是应用层协议证据，不是 TCP/TLS 抓包。不能恢复 TLS 密文、压缩前后的线路帧边界或 Chrome 未暴露的控制帧；不解密客户端自己的应用层加密。
- Canvas 视频有采样和编码损耗，不等于逐条 Canvas 绘制指令。仅录制 DOM 中的 HTMLCanvasElement；未挂载到 DOM 的中间 Canvas、独立 OffscreenCanvas、CSS/DOM 覆盖层和音频不在视频范围内。绘制到可捕获主画布的最终内容才会进入视频。
- 跨域污染的 Canvas 会触发浏览器安全限制，扩展记录错误，不绕过限制。WebGL、OffscreenCanvas 转交后的占位画布和 GPU/浏览器组合是否能输出有效视频，需要检查对应录制；本地自动测试验证的是 2D Canvas。
- 保持游戏标签页可见。后台标签、最小化、系统休眠会让浏览器暂停渲染或延迟视频分块，不能保证固定帧率；可见性变化和可观察到的轨道静音会记入日志。
- 正常停止会等待最后一块。直接关闭/刷新页面、关闭浏览器、扩展更新、磁盘写满或崩溃可能失去尚未提交的数据和视频尾部。旧视频段与已提交的日志仍保留；请检查 `status`、`warningCount`、`complete` 以及 `error` / `gap` / `document-end` 事件。
- 录制期间打开该游戏标签页的 DevTools、取消 Chrome 的调试提示或导航到非 florr.io 地址，会结束/中断录制。要观察加载过程，请通过扩展开始按钮先启用观察器再刷新。
- 扩展捕获的是所选标签页及 Chrome 关联子目标中暴露的所有 WebSocket，包括可能存在的附属连接；没有按服务器地址过滤或改写协议。
- 握手头、聊天和游戏消息可能包含账号凭据及其他个人信息。录制只保存在本地；分享证据前应自行审查并移除不需要公开的内容。

## 开发验证

在仓库根目录运行：

```sh
npm run test:recorder
npm run test:recorder:browser
```

浏览器测试需要本机 Chrome（默认 macOS 安装路径，也可通过 `WORLD_BROWSER` 指定）、OpenSSL 及允许本地监听/启动浏览器的执行环境。使用独立临时配置，通过 `Extensions.loadUnpacked` 加载扩展；该测试接口需要较新的 Chrome。不会登录或请求线上 florr.io：临时浏览器将 florr.io 仅映射到本机，页面、Worker 和 WSS 回显均由带临时证书的本地 HTTPS 服务提供，其余域名解析全部阻止。证书忽略和域名映射仅用于测试浏览器。

覆盖 UTF-8 文本、ArrayBuffer、Blob、Worker 首包和回包、握手、场景标记、Canvas 尺寸变化、最终分块收尾、可解码且含实际绘制像素的 WebM、TAR 内容及关闭标签后的数据保留。测试完成后清理临时浏览器配置。

浏览器测试还覆盖 240 条突发消息、超过 200 条事件后的分页导出、实际管理页按钮和可选自动录制。测试报告、管理页截图和本地 fixture 录制包写入已忽略的 `reports/local/recorder/`，不包含真实线上数据。

API 依据：

- [Chrome debugger / flat child sessions](https://developer.chrome.com/docs/extensions/reference/api/debugger)
- [CDP Network](https://chromedevtools.github.io/devtools-protocol/tot/Network/)
- [Media Capture from DOM Elements](https://w3c.github.io/mediacapture-fromelement/)
- [MediaStream Recording](https://www.w3.org/TR/mediastream-recording/)
