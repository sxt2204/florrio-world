import { appendRecords, listSessions, putSession } from './database.js';
import { allowedUrl, base64Bytes, FORMAT, networkRecord, settings, WS_METHODS } from './protocol.js';
import { installSendObserver } from './send-observer.js';

const active = new Map();
const autoSeen = new Set();
const MAX_PENDING_BYTES = 64 * 1024 * 1024;
const command = (target, method, params = {}) => chrome.debugger.sendCommand(target, method, params);
const nowEvent = (kind, extra = {}) => ({ kind, receivedAt: Date.now(), ...extra });
function stateFor(session, documents = []) {
  return {
    id: session.id, tabId: session.tabId, settings: session.settings,
    bindingName: `__florrioRecorder_${session.id.replaceAll('-', '')}`,
    pending: [], pendingBytes: 0, tail: Promise.resolve(), stopping: false,
    timer: null, documents: new Map(documents), contexts: new Map(),
  };
}
const ready = (async () => {
  const { activeSessions = {} } = await chrome.storage.session.get('activeSessions');
  const attached = new Set((await chrome.debugger.getTargets()).filter(t => t.attached).map(t => t.tabId));
  for (const session of await listSessions()) {
    if (!['recording', 'stopping'].includes(session.status)) continue;
    const saved = activeSessions[session.tabId];
    if ((saved?.id || saved) === session.id && attached.has(session.tabId)) {
      const state = stateFor(session, saved.documents || []);
      active.set(session.tabId, state);
      await appendRecords(session.id, [{ event: nowEvent('gap', {
        message: '扩展后台重新启动；中断期间的事件不能保证完整。',
      }) }]);
    } else {
      await appendRecords(session.id, [{ event: nowEvent('gap', {
        message: '浏览器或扩展上次未正常停止，保留已提交的数据。',
      }) }], { status: 'interrupted', stoppedAt: Date.now() });
    }
  }
})();

async function rememberActive() {
  await chrome.storage.session.set({ activeSessions: Object.fromEntries(
    [...active].map(([tabId, state]) => [tabId, { id: state.id, documents: [...state.documents] }]),
  ) });
}

function flush(state) {
  clearTimeout(state.timer);
  state.timer = null;
  if (!state.pending.length) return state.tail;
  const pending = state.pending.splice(0);
  const size = pending.reduce((sum, item) => sum + item.size, 0);
  state.tail = state.tail.then(() => appendRecords(state.id, pending));
  state.tail.then(() => {
    state.pendingBytes -= size;
    for (const item of pending) item.resolve();
  }, (error) => {
    state.pendingBytes -= size;
    for (const item of pending) item.reject(error);
  });
  return state.tail;
}

function queue(state, event, chunk) {
  const size = (chunk?.size || 0) + (event.params?.response?.payloadData?.length || event.payloadData?.length || 1024);
  if (state.pendingBytes + size > MAX_PENDING_BYTES) {
    return Promise.reject(new Error('本地写入跟不上采集速度，已停止录制以避免静默丢包'));
  }
  state.pendingBytes += size;
  const saved = new Promise((resolve, reject) => state.pending.push({ event, chunk, size, resolve, reject }));
  if (state.pending.length >= 500) void flush(state).catch(() => {});
  else if (!state.timer) state.timer = setTimeout(() => { void flush(state).catch(() => {}); }, 100);
  return saved;
}

async function failure(state, error) {
  if (state.failed) return;
  state.failed = true;
  const message = String(error?.message || error);
  await chrome.storage.local.set({ lastError: { sessionId: state.id, message, at: Date.now() } });
  await chrome.action.setBadgeText({ tabId: state.tabId, text: 'ERR' }).catch(() => {});
  void finish(state, 'error', message).catch(() => {});
}

async function enableTarget(target, state, type = 'page') {
  await command(target, 'Network.enable');
  await command(target, 'Runtime.enable');
  await command(target, 'Runtime.addBinding', { name: state.bindingName });
  const expression = `(${installSendObserver.toString()})(${JSON.stringify(state.bindingName)})`;
  if (type === 'page' || type === 'iframe') {
    await command(target, 'Page.enable');
    await command(target, 'Page.addScriptToEvaluateOnNewDocument', { source: expression });
  }
  await command(target, 'Runtime.evaluate', { expression });
  await command(target, 'Target.setAutoAttach', {
    autoAttach: true, waitForDebuggerOnStart: true, flatten: true,
    filter: [
      { type: 'worker', exclude: false }, { type: 'iframe', exclude: false },
      { type: 'shared_worker', exclude: false }, { type: 'service_worker', exclude: false },
      { exclude: true },
    ],
  });
}

async function start(tabId, options) {
  await ready;
  if (active.has(tabId)) throw new Error('该标签页已经在录制');
  const tab = await chrome.tabs.get(tabId);
  if (!allowedUrl(tab.url)) throw new Error('请先打开 https://florr.io/ 游戏标签页');
  const config = settings(options);
  autoSeen.add(tabId);
  await chrome.storage.local.set({ recorderSettings: config });
  const session = {
    id: crypto.randomUUID(), format: FORMAT, tabId, url: tab.url, title: tab.title,
    startedAt: Date.now(), status: 'recording', settings: config,
    eventCount: 0, frameCount: 0, networkBytes: 0, apiBytes: 0, apiMessageCount: 0,
    videoBytes: 0, warningCount: 0, videos: {},
    userAgent: navigator.userAgent, extensionVersion: chrome.runtime.getManifest().version,
  };
  await chrome.debugger.attach({ tabId }, '1.3');
  const state = stateFor(session);
  try {
    await putSession(session);
    active.set(tabId, state);
    await rememberActive();
    await enableTarget({ tabId }, state);
    await queue(state, nowEvent('session-start', {
      message: '已启用 Network；随后刷新页面，采集新页面从握手开始的连接。',
    }));
    await chrome.action.setBadgeBackgroundColor({ tabId, color: '#c53645' });
    await chrome.action.setBadgeText({ tabId, text: 'REC' });
    // Always reload AFTER enabling Network and auto-attach, so startup packets are captured.
    await chrome.tabs.reload(tabId, { bypassCache: true });
    return { id: session.id };
  } catch (error) {
    await chrome.debugger.detach({ tabId }).catch(() => {});
    active.delete(tabId);
    await rememberActive();
    await appendRecords(session.id, [{ event: nowEvent('error', { message: String(error.message) }) }],
      { status: 'error', stoppedAt: Date.now() }).catch(() => {});
    throw error;
  }
}

async function finish(state, status = 'stopped', reason = 'user') {
  if (state.finishPromise) return state.finishPromise;
  state.stopping = true;
  state.finishPromise = (async () => {
    // Each document acknowledges only after MediaRecorder's FINAL chunk was committed.
    const results = await Promise.allSettled([...state.documents.keys()].map(documentId =>
      Promise.race([
        chrome.tabs.sendMessage(state.tabId, { type: 'capture-stop', sessionId: state.id }, { documentId }),
        new Promise((_, reject) => setTimeout(() => reject(new Error('等待视频收尾超时')), 10000)),
      ]),
    ));
    // Let pending Blob.arrayBuffer() observations reach Runtime.bindingCalled before detach.
    await Promise.allSettled([...state.contexts.values()].map(({ target, contextId }) =>
      command(target, 'Runtime.evaluate', {
        expression: `globalThis[${JSON.stringify(`${state.bindingName}Flush`)}]?.()`,
        contextId, awaitPromise: true, timeout: 3000,
      }),
    ));
    await chrome.debugger.detach({ tabId: state.tabId }).catch(() => {});
    try {
      for (const result of results) {
        if (result.status === 'rejected' || !result.value?.ok) {
          state.pending.push({ event: nowEvent('gap', {
            message: '页面已关闭或视频收尾失败；检查 videos 中的 complete 字段。',
          }), size: 0, resolve() {}, reject() {} });
        }
      }
      await flush(state);
      await appendRecords(state.id, [{ event: nowEvent('session-stop', { reason }) }], {
        status, stoppedAt: Date.now(), stopReason: reason,
      });
    } catch (error) {
      await chrome.storage.local.set({ lastError: {
        sessionId: state.id, message: String(error.message), at: Date.now(),
      } });
      // A fresh transaction can still persist diagnostics after a failed batch.
      await appendRecords(state.id, [{ event: nowEvent('error', { message: String(error.message) }) }], {
        status: 'error', stoppedAt: Date.now(), stopReason: String(error.message),
      }).catch(() => {});
    } finally {
      active.delete(state.tabId);
      await rememberActive();
      await chrome.action.setBadgeText({ tabId: state.tabId, text: status === 'error' ? 'ERR' : '' }).catch(() => {});
    }
  })();
  return state.finishPromise;
}

chrome.debugger.onEvent.addListener((source, method, params) => {
  void (async () => {
    await ready;
    const state = active.get(source.tabId);
    if (!state || state.failed) return;
    if (method === 'Target.attachedToTarget') {
      const child = { tabId: source.tabId, sessionId: params.sessionId };
      try {
        await enableTarget(child, state, params.targetInfo.type);
        await queue(state, nowEvent('target-attached', { target: params.sessionId, info: params.targetInfo }));
      } catch (error) {
        await queue(state, nowEvent('gap', { message: `子目标采集未完全启用: ${error.message}`, target: params.sessionId }));
      } finally {
        // A worker is paused only while its Network observer is installed.
        await command(child, 'Runtime.runIfWaitingForDebugger').catch(() => {});
      }
    } else if (method === 'Runtime.executionContextCreated') {
      const context = params.context;
      state.contexts.set(`${source.sessionId || 'page'}:${context.id}`, { target: source, contextId: context.id });
    } else if (method === 'Runtime.executionContextDestroyed') {
      state.contexts.delete(`${source.sessionId || 'page'}:${params.executionContextId}`);
    } else if (method === 'Runtime.executionContextsCleared' || method === 'Target.detachedFromTarget') {
      const target = method === 'Target.detachedFromTarget' ? params.sessionId : source.sessionId || 'page';
      for (const key of state.contexts.keys()) if (key.startsWith(`${target}:`)) state.contexts.delete(key);
    } else if (method === 'Runtime.bindingCalled' && params.name === state.bindingName) {
      const event = JSON.parse(params.payload);
      if (!['websocket-api-open', 'websocket-api-send', 'gap'].includes(event.kind)) return;
      await queue(state, {
        ...event, receivedAt: Date.now(), target: source.sessionId || 'page',
        executionContextId: params.executionContextId,
      });
    } else if (WS_METHODS.has(method)) {
      await queue(state, networkRecord(source, method, params));
    }
  })().catch(error => {
    const state = active.get(source.tabId);
    if (state) void failure(state, error);
  });
});

chrome.debugger.onDetach.addListener((source, reason) => {
  void ready.then(() => {
    const state = active.get(source.tabId);
    if (state && !state.stopping) return finish(state, 'interrupted', `debugger-detached:${reason}`);
  }).catch(() => {});
});
chrome.tabs.onRemoved.addListener(tabId => {
  autoSeen.delete(tabId);
  void ready.then(() => {
    const state = active.get(tabId);
    if (state) return finish(state, 'interrupted', 'tab-closed');
  }).catch(() => {});
});
chrome.tabs.onUpdated.addListener((tabId, change, tab) => {
  void ready.then(async () => {
    if (change.url && !allowedUrl(change.url)) {
      autoSeen.delete(tabId);
      const state = active.get(tabId);
      if (state) await finish(state, 'interrupted', 'left-florr.io');
    }
    if (change.status !== 'complete' || !allowedUrl(tab.url) || active.has(tabId) || autoSeen.has(tabId)) return;
    const preferences = await chrome.storage.local.get(['autoRecord', 'recorderSettings']);
    if (!preferences.autoRecord) return;
    autoSeen.add(tabId);
    try { await start(tabId, preferences.recorderSettings); }
    catch (error) {
      await chrome.storage.local.set({ lastError: { message: `自动录制失败: ${error.message}`, at: Date.now() } });
    }
  }).catch(() => {});
});

async function handle(message, sender) {
  await ready;
  const state = active.get(sender.tab?.id);
  if (message.type === 'capture-ready') {
    if (!state || state.stopping) return { active: false };
    state.documents.set(sender.documentId, sender.frameId);
    await rememberActive();
    return { active: true, sessionId: state.id, settings: state.settings };
  }
  if (message.type === 'capture-event') {
    if (!state || state.failed || state.id !== message.sessionId || !sender.documentId) {
      throw new Error('录制已结束');
    }
    const event = message.event;
    const kinds = ['canvas-start', 'canvas-chunk', 'canvas-stop', 'canvas-resize', 'visibility', 'document-end', 'error', 'gap'];
    if (!kinds.includes(event?.kind) || !Number.isFinite(event.wallTimeMs)) throw new Error('无效的画面事件');
    if (event.videoId && !/^[a-zA-Z0-9-]{1,80}$/.test(event.videoId)) throw new Error('无效的视频 ID');
    const chunk = message.base64 ? new Blob([base64Bytes(message.base64)]) : undefined;
    if (!state.documents.has(sender.documentId)) {
      state.documents.set(sender.documentId, sender.frameId);
      await rememberActive();
    }
    await queue(state, {
      ...event, receivedAt: Date.now(), documentId: sender.documentId,
      frameId: sender.frameId, documentUrl: sender.url,
    }, chunk);
    if (event.kind === 'document-end') {
      state.documents.delete(sender.documentId);
      await rememberActive();
    }
    return {};
  }
  // Content scripts cannot invoke privileged recording controls.
  if (sender.id !== chrome.runtime.id || !sender.url?.startsWith(chrome.runtime.getURL(''))) {
    throw new Error('仅扩展页面可操作录制');
  }
  if (message.type === 'start') return start(message.tabId, message.settings);
  if (message.type === 'stop') {
    const target = [...active.values()].find(item => item.id === message.sessionId);
    if (target) await finish(target);
    return {};
  }
  if (message.type === 'marker') {
    const target = [...active.values()].find(item => item.id === message.sessionId);
    if (!target || target.stopping) throw new Error('请先开始录制');
    await queue(target, nowEvent('marker', { text: String(message.text).slice(0, 2000) }));
    return {};
  }
  if (message.type === 'status') return {
    active: [...active.values()].map(s => ({ id: s.id, tabId: s.tabId, stopping: s.stopping })),
    lastError: (await chrome.storage.local.get('lastError')).lastError,
  };
  if (message.type === 'flush') {
    const target = [...active.values()].find(item => item.id === message.sessionId);
    if (target) await flush(target);
    return {};
  }
  throw new Error('未知操作');
}
chrome.runtime.onMessage.addListener((message, sender, respond) => {
  handle(message, sender).then(
    result => respond({ ok: true, ...result }),
    error => {
      if (message.type === 'capture-event') {
        const state = active.get(sender.tab?.id);
        if (state && !state.stopping) void failure(state, error);
      }
      respond({ ok: false, error: String(error.message || error) });
    },
  );
  return true;
});
