// Serialized into each page/worker by CDP before its scripts run. Keep it self-contained.
// Chromium can report an empty CDP payload for send(Blob); record API bytes independently.
export function installSendObserver(bindingName) {
  if (globalThis[`${bindingName}Installed`]) return;
  if (typeof WebSocket !== 'function') return;
  const Native = WebSocket;
  const nativeSend = Native.prototype.send;
  const sockets = new WeakMap();
  const pending = new Set();
  const waiting = [];
  let observing = true, waitingBytes = 0, dropped = 0, retry, missingSince;
  let observedSend, observedSocket;
  const clock = () => performance.timeOrigin + performance.now();
  function uninstall() {
    observing = false;
    clearTimeout(retry);
    if (Native.prototype.send === observedSend) Native.prototype.send = nativeSend;
    if (globalThis.WebSocket === observedSocket) globalThis.WebSocket = Native;
  }
  function drain() {
    clearTimeout(retry);
    const binding = globalThis[bindingName];
    if (typeof binding !== 'function') {
      missingSince ??= clock();
      if (clock() - missingSince > 5000) { uninstall(); waiting.length = 0; waitingBytes = 0; return; }
      if (waiting.length) retry = setTimeout(drain, 10);
      return;
    }
    missingSince = undefined;
    try {
      if (dropped) {
        binding(JSON.stringify({ kind: 'gap', wallTimeMs: clock(), message: `Runtime 绑定未就绪，${dropped} 条发送端证据未保存` }));
        dropped = 0;
      }
      while (waiting.length) binding(waiting.shift());
    } catch {
      // Debugger detach removes the binding; release hooks instead of keeping work in the game.
      uninstall();
      waiting.length = 0;
    }
    waitingBytes = 0;
  }
  const emit = event => {
    try {
      const payload = JSON.stringify(event);
      if (waitingBytes + payload.length > 64 * 1024 * 1024) { dropped++; return; }
      waiting.push(payload);
      waitingBytes += payload.length;
      drain();
    } catch {}
  };
  const error = value => emit({ kind: 'gap', wallTimeMs: clock(), message: `发送端观察失败: ${String(value?.message || value)}` });
  function identify(socket) {
    let state = sockets.get(socket);
    if (!state) {
      state = { apiSocketId: crypto.randomUUID(), url: socket.url, sendOrdinal: 0 };
      sockets.set(socket, state);
      emit({ kind: 'websocket-api-open', wallTimeMs: clock(), ...state });
    }
    return state;
  }
  function base64(bytes) {
    let binary = '';
    for (let i = 0; i < bytes.length; i += 32768) binary += String.fromCharCode(...bytes.subarray(i, i + 32768));
    return btoa(binary);
  }
  observedSend = function (data) {
    // Native validation and send happen exactly once; observer failures cannot affect the game.
    const result = Reflect.apply(nativeSend, this, arguments);
    if (!observing) return result;
    try {
      const state = identify(this);
      const identity = {
        apiSocketId: state.apiSocketId, url: state.url, sendOrdinal: ++state.sendOrdinal,
        wallTimeMs: clock(), readyState: this.readyState, bufferedAmount: this.bufferedAmount,
      };
      let bytes, dataType;
      if (typeof data === 'string') { bytes = new TextEncoder().encode(data); dataType = 'string'; }
      else if (data instanceof Blob) { dataType = 'Blob'; }
      else if (ArrayBuffer.isView(data)) {
        bytes = new Uint8Array(data.buffer, data.byteOffset, data.byteLength).slice(); dataType = data.constructor.name;
      } else if (data instanceof ArrayBuffer) { bytes = new Uint8Array(data).slice(); dataType = 'ArrayBuffer'; }
      else throw new Error('未知 send 参数类型；未重复执行可能有副作用的字符串转换');
      const task = (async () => {
        if (dataType === 'Blob') bytes = new Uint8Array(await data.arrayBuffer());
        const parts = Math.max(1, Math.ceil(bytes.length / (256 * 1024)));
        for (let part = 0; part < parts; part++) {
          const piece = bytes.subarray(part * 256 * 1024, (part + 1) * 256 * 1024);
          emit({
            kind: 'websocket-api-send', ...identity, dataType, encoding: 'base64',
            part, parts, totalByteLength: bytes.length, byteLength: piece.length,
            payloadData: base64(piece),
          });
        }
      })();
      pending.add(task);
      task.catch(error).finally(() => pending.delete(task));
    } catch (value) { error(value); }
    return result;
  };
  Native.prototype.send = observedSend;
  observedSocket = new Proxy(Native, {
    construct(target, args, newTarget) {
      const socket = Reflect.construct(target, args, newTarget);
      try { identify(socket); } catch (value) { error(value); }
      return socket;
    },
  });
  globalThis.WebSocket = observedSocket;
  globalThis[`${bindingName}Flush`] = async () => {
    uninstall();
    await Promise.allSettled([...pending]);
    drain();
  };
  globalThis[`${bindingName}Installed`] = true;
}
