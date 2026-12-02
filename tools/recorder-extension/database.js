const NAME = 'florrio-local-recorder';
let database;
const request = (req) => new Promise((resolve, reject) => {
  req.onsuccess = () => resolve(req.result);
  req.onerror = () => reject(req.error);
});
const complete = (tx) => new Promise((resolve, reject) => {
  tx.oncomplete = () => resolve();
  tx.onabort = () => reject(tx.error || new Error('本地数据库事务中断'));
  tx.onerror = () => {}; // onabort reports the original error.
});

export async function openDatabase() {
  if (!database) database = new Promise((resolve, reject) => {
    const req = indexedDB.open(NAME, 1);
    req.onupgradeneeded = () => {
      req.result.createObjectStore('sessions', { keyPath: 'id' });
      req.result.createObjectStore('events', { keyPath: ['sessionId', 'sequence'] });
      req.result.createObjectStore('chunks', { keyPath: ['sessionId', 'videoId', 'index'] });
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => { database = undefined; reject(req.error); };
  });
  return database;
}

export async function listSessions() {
  const db = await openDatabase();
  return (await request(db.transaction('sessions').objectStore('sessions').getAll()))
    .sort((a, b) => b.startedAt - a.startedAt);
}

export async function getSession(id) {
  const db = await openDatabase();
  return request(db.transaction('sessions').objectStore('sessions').get(id));
}

export async function putSession(session) {
  const db = await openDatabase();
  const tx = db.transaction('sessions', 'readwrite');
  const done = complete(tx);
  tx.objectStore('sessions').put(session);
  await done;
}

// Events, video bytes, counters and video manifests commit atomically.
export async function appendRecords(id, records, patch = {}) {
  const db = await openDatabase();
  const tx = db.transaction(['sessions', 'events', 'chunks'], 'readwrite');
  const done = complete(tx);
  const store = tx.objectStore('sessions');
  try {
    const session = await request(store.get(id));
    if (!session) throw new Error('录制不存在');
    for (const { event, chunk } of records) {
      const saved = {
        ...event, sessionId: id, sequence: ++session.eventCount,
        relativeMs: (event.wallTimeMs ?? event.receivedAt) - session.startedAt,
      };
      tx.objectStore('events').add(saved);
      if (event.kind === 'websocket' && event.direction) {
        session.frameCount++;
        session.networkBytes += event.byteLength;
      }
      if (event.kind === 'websocket-api-send') {
        session.apiBytes = (session.apiBytes || 0) + event.byteLength;
        if (event.part === 0) session.apiMessageCount = (session.apiMessageCount || 0) + 1;
      }
      if (event.kind === 'canvas-start') {
        session.videos[event.videoId] = {
          ...event, chunks: 0, bytes: 0, complete: false,
          file: `canvas/${event.videoId}.webm`,
        };
      }
      if (chunk) {
        const video = session.videos[event.videoId];
        if (!video || event.index !== video.chunks) throw new Error('视频分块序号不连续');
        tx.objectStore('chunks').add({
          sessionId: id, videoId: event.videoId, index: event.index, data: chunk,
        });
        video.chunks++;
        video.bytes += chunk.size;
        session.videoBytes += chunk.size;
      }
      if (event.kind === 'canvas-stop' && session.videos[event.videoId]) {
        Object.assign(session.videos[event.videoId], { complete: true, stoppedAt: event.wallTimeMs });
      }
      if (event.kind === 'error' || event.kind === 'gap') session.warningCount++;
    }
    Object.assign(session, patch);
    store.put(session);
  } catch (error) {
    tx.abort();
    await done.catch(() => {});
    throw error;
  }
  await done;
}

function sessionRange(id) { return IDBKeyRange.bound([id], [id, []]); }

// Page through IndexedDB; never collect an entire long recording in memory.
export async function* records(id, storeName = 'events', batchSize = 200) {
  const db = await openDatabase();
  let after;
  while (true) {
    const tx = db.transaction(storeName);
    const batch = await new Promise((resolve, reject) => {
      const result = [];
      const range = after ? IDBKeyRange.bound(after, [id, []], true) : sessionRange(id);
      const req = tx.objectStore(storeName).openCursor(range);
      req.onerror = () => reject(req.error);
      req.onsuccess = () => {
        const cursor = req.result;
        if (!cursor || result.length === batchSize) return resolve(result);
        result.push({ key: cursor.key, value: cursor.value });
        cursor.continue();
      };
    });
    if (!batch.length) return;
    for (const item of batch) yield item.value;
    after = batch.at(-1).key;
  }
}

export async function videoChunk(id, videoId, index) {
  const db = await openDatabase();
  return (await request(db.transaction('chunks').objectStore('chunks').get([id, videoId, index])))?.data;
}

export async function deleteSession(id) {
  const db = await openDatabase();
  const tx = db.transaction(['sessions', 'events', 'chunks'], 'readwrite');
  const done = complete(tx);
  tx.objectStore('sessions').delete(id);
  tx.objectStore('events').delete(sessionRange(id));
  tx.objectStore('chunks').delete(sessionRange(id));
  await done;
}
