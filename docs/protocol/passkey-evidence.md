# 原客户端 Passkey 协议证据

适用 build：`367f7f58cf1d58cdab9c5375804f83d84adb471f`。
WASM SHA-256：`0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10`。

本次复用已归档的 REA/WABT 1.0.42 证据
`reference/2026-12-04/evidence/client-update/rea-new-complete.json.gz`，Evidence ID
`ev_9202cbadd9bab99ac8509cdd79842c5b403e615a2a47906b5efcecc3abd613c3`。
下列 WAT 行号均相对于同目录的 `new.wat.gz` 解压文本；WAT 是原件反汇编，不是源代码。
字段结论来自该文本及冻结 `reference/2026-12-04/client.js` 的桥实现。

## 连接与挑战

原生 “Sign in with Passkey” 按钮由 `f4529` 把认证状态字节 `5149224` 置为 1；
“Add a Passkey” 由 `f2130` 置为 2。状态 1 / 2 分别对应 get / create。
新连接仍使用标准 guest hello：transport 48、build C string、
`localStorage.cp6_player_id` C string、resource build C string。
`f3402`（1422406 起）从 `cp6_player_id` 读取该字段，没有独立 Passkey transport hello。
`f1421`（434104 左右）在状态 1 时排队 reliable command 3；
`f2130`（897303–897335）在状态 2 时排队同一个空负载请求。

服务端挑战为 reliable command **11**，负载为 `varuint(length), challenge bytes`。
`f1969` 的分支 741334–743981 先用 `f970` 读取字节向量，再按认证状态调用原生桥。
挑战字节未经字符串化，直接传给 `publicKey.challenge`。

原始 JS 桥 **4558949** 已根据 `location.hostname` 返回 RP ID：
`florr.io` 或其子域归一到 `florr.io`，其他主机保留当前 hostname。
因此 localhost 使用原件逻辑即可，不需要修改 RP 桥。

## 创建回传：C→S reliable command 89

原始 create 桥 **4544657** 调用 `navigator.credentials.create`，使用
`residentKey: required`、`requireResidentKey: true`、`userVerification: discouraged`、
`attestation: none`，公布 ES256（-7）和 RS256（-257）算法。
结果通过 `_cp6_auth_create_done`（`f5980`，2038528 起）和 `f2496` 回调表到 `f4252`。
回调对象 vtable 位于 `4488356`，其 `+24` 的表项 6864 指向 `f4252`。

`f4252`（1466656 起）写入下列完整负载：

```text
89
varuint(blob length)
blob {
  varuint(credential ID length), credential ID bytes
  varint32-ZigZag(public key algorithm)
  varuint(SPKI DER length), SPKI DER bytes
  clientDataJSON C string
}
```

算法字段来自结果对象 `+32`，写入时执行 `(alg << 1) XOR (alg >> 31)`
（1466800 起），所以 -7 / -257 分别编码为 13 / 513。
`credential ID` 是 `credential.rawId`；公钥是 `response.getPublicKey()` 的 SPKI，
不是 COSE key。`f4252` 在 1467239 写入命令 89，再写整段 blob 的长度。
JSON 在 native 中作为字符串再以 C string 写出。

该原生负载没有 `attestationObject`、`authenticatorData` 或创建签名。
因此创建阶段能校验挑战、clientData 的类型与来源以及支持的公钥格式/算法；
不能从此负载证明用户在创建时的 UP/UV 标志或 RP ID hash。
新增凭据必须绑定已经通过现有凭据获得的账户会话，登录时再校验完整 assertion。

## 登录回传：C→S reliable command 51

原始 get 桥 **4546357** 调用 `navigator.credentials.get`，使用
`mediation: optional`、`userVerification: discouraged`，没有 `allowCredentials`。
结果通过 `_cp6_auth_get_done`（`f5978`，2038220 起）和 `f2495` 到 `f4249`。
回调对象 vtable 位于 `4488320`，其 `+24` 的表项 6857 指向 `f4249`。

`f4249`（1464970 起）写入：

```text
51
varuint(blob length)
blob {
  clientDataJSON C string
  varuint(authenticatorData length), authenticatorData bytes
  varuint(signature length), signature bytes
  userHandle C string
  varuint(credential ID length), credential ID bytes
}
```

对象偏移依次为 `+0` JSON string、`+12` authenticatorData vector、
`+28` signature vector、`+44` userHandle string、`+56` rawId vector。
`f4249` 在 1465792 写入命令 51，再写整段 blob 长度。
authenticatorData / signature / rawId 保留原二进制；userHandle 从原二进制复制成 native 字符串，
以 C string 发出，缺失 userHandle 发空字符串。因此本地账号 handle 使用无 NUL 的 ASCII。
两个回传都必须独立校验外层长度、各字段上限及 blob 无尾随字节。

## 账号 handle 与 profile

profile v12 的第一条 C string 由 `f1720` 在 633821–633900 读入 `5149240`。
command 11 的 create 分支在 741686–741710 将该字段直接复制为 `user.id`；
原 JS 使用 `O.slice` 传入原始 UTF-8 字节，**没有 base64 解码**。
所以该字段必须是稳定、非秘密、至多 64 字节的账户 handle，不能继续使用访客 bearer token。
持久访问凭据仍由独立的 identity command 92 写入 `cp6_player_id`。

第二条 profile C string 存在 `5149252`，是 support PIN；`f1502`
（542738 起）将它传入 `UI/Login/SupportPIN` 模板（原字符串地址 113125），
隐藏时使用 `UI/Login/SupportPINHidden`（81580）。本地没有支持后台，保持为空，不能填入昵称。
第三条永久昵称存在 `5149264`。
create 的 `user.name` / `displayName` 优先使用永久昵称，空昵称使用原件 fallback。
RP display name 是原件固定的 `florr.io`。
登录后的 command 24 会比较缓存 assertion userHandle 与 profile 第一条 string
（754252–754300），匹配后调用 `signalCurrentUserDetails`（桥 4547921），并释放缓存 assertion。
普通初始 profile 不会把认证状态 1 清零。

服务端 profile 中 `hasPasskey` 是四个 packed bool 的第四位（mask 8），
不得新增对齐字节或借用旧第三位。

## 失败与重试

S→C reliable command **34** 的负载是 `varuint(rawId length), rawId bytes`。
原件将其交给 `PublicKeyCredential.signalUnknownCredential`（桥 4548206）；
它不是通用认证状态重置命令。

S→C reliable command **84** 无负载。
`f1969`（774010–774014）调用 `f1500`（542424 起），后者清除认证状态、缓存 assertion、
当前 profile 和原生登录状态，并调用 `preventSilentAccess`。
它可用于失败后回到原生登录页，随后用户可以重新点选登录。
浏览器取消 create/get 本身通过原 callback 的失败路径返回，不会发送 89/51。

失败后的重新连接还可能产生 C→S command **70**。`f1969` 在 770469 写入该命令，
770476–770568 写入 varuint blob 长度，随后拷贝初始化数据并排队。
运行时失败重试观察到 531 字节的 blob；本地只按已确认的长度边界读取并确认，
不把该数据当作权威账户状态。遗漏该边界会阻断同一可靠队列后面的 command 3。

## 边界与运行时观察

临时本地宿主与真实冻结客户端的 headless Chrome 观察确认：点击原生
“Sign in with Passkey” 后，第一个 game frame 是标准 48 hello；现有服务端发出普通
访客 profile 后会先呈现 Guest / Ready，内存观测为 auth state 1、busy 0、profile ready 1。
这次观察只证明进入协议的路径，不证明凭据创建或签名验证成功。
最终注册、刷新、跨浏览器恢复、失败重试和重启恢复由
`tools/client/passkey-test.mjs` 的 `reports/local/passkey/report.json` 单独记录。
