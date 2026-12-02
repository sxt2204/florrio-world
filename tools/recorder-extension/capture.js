(() => {
  const KEY = '__florrioLocalCanvasRecorderV1';
  if (globalThis[KEY]) { void globalThis[KEY].activate(); return; }
  const entries = new Map();
  let config, enabled = false, timer, observer, scanning = false, activating;
  const wallTime = () => performance.timeOrigin + performance.now();
  async function rpc(message) {
    const result = await chrome.runtime.sendMessage(message);
    if (!result?.ok) throw new Error(result?.error || '扩展后台未响应');
    return result;
  }
  const emit = (kind, extra = {}, base64) => rpc({
    type: 'capture-event', sessionId: config.sessionId,
    event: { kind, wallTimeMs: wallTime(), ...extra }, base64,
  });
  function base64(bytes) {
    let binary = '';
    for (let i = 0; i < bytes.length; i += 32768) {
      binary += String.fromCharCode(...bytes.subarray(i, i + 32768));
    }
    return btoa(binary);
  }
  async function report(error, extra = {}) {
    const message = String(error?.message || error);
    await emit('error', { message, ...extra }).catch(() => {});
    await chrome.storage.local.set({ lastError: { sessionId: config.sessionId, message, at: Date.now() } }).catch(() => {});
  }
  function startCanvas(canvas) {
    const videoId = crypto.randomUUID();
    let stream;
    try {
      stream = canvas.captureStream(config.settings.fps);
      const mimeType = ['video/webm;codecs=vp9', 'video/webm;codecs=vp8', 'video/webm']
        .find(type => MediaRecorder.isTypeSupported(type));
      if (!mimeType) throw new Error('浏览器不支持 WebM Canvas 录制');
      const recorder = new MediaRecorder(stream, {
        mimeType, videoBitsPerSecond: config.settings.videoBitsPerSecond,
      });
      const entry = {
        canvas, videoId, stream, recorder, width: canvas.width, height: canvas.height,
        startedAt: wallTime(), index: 0, pendingBytes: 0,
        tail: emit('canvas-start', {
          videoId, canvasId: canvas.id, width: canvas.width, height: canvas.height,
          mimeType: recorder.mimeType, fps: config.settings.fps,
          videoBitsPerSecond: config.settings.videoBitsPerSecond,
        }),
      };
      entry.tail.catch(error => { void report(error, { videoId }); });
      entry.stopped = new Promise(resolve => {
        recorder.onstop = () => { entry.recordingStoppedAt = wallTime(); resolve(); };
      });
      recorder.ondataavailable = (event) => {
        if (!event.data.size) return;
        const at = wallTime();
        entry.pendingBytes += event.data.size;
        if (entry.pendingBytes > 64 * 1024 * 1024) {
          entry.broken = true;
          void report(new Error('视频待写入队列超过 64 MiB；该视频已停止'), { videoId });
          if (recorder.state !== 'inactive') recorder.stop();
          return;
        }
        entry.tail = entry.tail.then(async () => {
          // Chrome extension messaging uses JSON; bound each base64 message to 256 KiB.
          for (let offset = 0; offset < event.data.size; offset += 256 * 1024) {
            const bytes = new Uint8Array(await event.data.slice(offset, offset + 256 * 1024).arrayBuffer());
            await emit('canvas-chunk', {
              videoId, index: entry.index++, byteLength: bytes.length,
              wallTimeMs: at, timecode: event.timecode, blobOffset: offset,
            }, base64(bytes));
          }
          entry.pendingBytes -= event.data.size;
        });
        entry.tail.catch(error => {
          entry.broken = true;
          void report(error, { videoId });
          if (recorder.state !== 'inactive') recorder.stop();
        });
      };
      recorder.onerror = event => {
        entry.broken = true;
        void report(event.error || new Error('MediaRecorder 录制失败'), { videoId });
      };
      for (const track of stream.getTracks()) {
        track.onmute = () => { void emit('gap', { videoId, message: 'Canvas 视频轨道静音，期间画面可能停留在上一帧' }).catch(() => {}); };
      }
      recorder.start(1000);
      entries.set(canvas, entry);
    } catch (error) {
      stream?.getTracks().forEach(track => track.stop());
      // Remember a failed canvas so a tainted canvas does not flood the log every scan.
      entries.set(canvas, { canvas, videoId, width: canvas.width, height: canvas.height, failed: true });
      void report(error, { videoId, canvasId: canvas.id });
    }
  }
  function stopCanvas(entry, reason) {
    if (entry.stopPromise) return entry.stopPromise;
    entry.stopPromise = (async () => {
      if (entry.failed) return;
      if (entry.recorder.state !== 'inactive') entry.recorder.stop();
      await entry.stopped;
      try {
        await entry.tail;
        if (!entry.broken) await emit('canvas-stop', {
          videoId: entry.videoId, reason, wallTimeMs: entry.recordingStoppedAt,
        });
      } finally {
        entry.stream.getTracks().forEach(track => track.stop());
      }
    })();
    return entry.stopPromise;
  }
  async function scan() {
    if (!enabled || scanning) return;
    scanning = true;
    try {
      for (const [canvas, entry] of entries) {
        const resized = canvas.width !== entry.width || canvas.height !== entry.height;
        // Finish an independent WebM every 30 seconds to bound damage on navigation/crashes.
        if (!canvas.isConnected || resized || (!entry.failed && wallTime() - entry.startedAt >= 30000)) {
          if (resized) await emit('canvas-resize', {
            videoId: entry.videoId, width: canvas.width, height: canvas.height,
          });
          await stopCanvas(entry, resized ? 'resize' : canvas.isConnected ? 'segment' : 'removed');
          entries.delete(canvas);
        }
      }
      if (enabled) for (const canvas of document.querySelectorAll('canvas')) {
        if (!entries.has(canvas) && canvas.width > 0 && canvas.height > 0) startCanvas(canvas);
      }
    } catch (error) { await report(error); }
    finally { scanning = false; }
  }
  async function stopAll(reason = 'user') {
    enabled = false;
    clearInterval(timer);
    observer?.disconnect();
    const results = await Promise.allSettled([...entries.values()].map(entry => stopCanvas(entry, reason)));
    entries.clear();
    const failed = results.find(result => result.status === 'rejected');
    if (failed) throw failed.reason;
  }
  async function activate() {
    if (enabled) return;
    if (activating) return activating;
    activating = (async () => {
      const result = await rpc({ type: 'capture-ready' });
      if (!result.active) return;
      config = result;
      enabled = true;
      observer = new MutationObserver(() => { void scan(); });
      observer.observe(document, { childList: true, subtree: true });
      timer = setInterval(() => { void scan(); }, 500);
      await emit('visibility', { state: document.visibilityState });
      await scan();
    })().catch(error => { if (config) void report(error); }).finally(() => { activating = null; });
    return activating;
  }
  chrome.runtime.onMessage.addListener((message, _sender, respond) => {
    if (message.type !== 'capture-stop' || message.sessionId !== config?.sessionId) return;
    stopAll().then(() => respond({ ok: true }), error => respond({ ok: false, error: error.message }));
    return true;
  });
  document.addEventListener('visibilitychange', () => {
    if (enabled) void emit('visibility', { state: document.visibilityState }).catch(() => {});
  });
  window.addEventListener('pagehide', () => {
    if (!enabled) return;
    // Unload cannot be awaited; already-committed chunks survive even if this final send is lost.
    void emit('document-end', { message: '页面离开；视频尾部可能未完成，请检查 complete 字段' }).catch(() => {});
    void stopAll('pagehide').catch(() => {});
  });
  window.addEventListener('pageshow', event => { if (event.persisted) void activate(); });
  globalThis[KEY] = { activate };
  void activate();
})();
