import { Transform } from 'node:stream';

const defaults = {
  latencyMs: 0,
  jitterMs: 0,
  bytesPerSecond: 0,
  fragmentBytes: 4096,
  maxQueuedBytes: 256 * 1024,
};
const ranges = {
  latencyMs: [0, 10000],
  jitterMs: [0, 10000],
  bytesPerSecond: [0, 1e9],
  fragmentBytes: [1, 65536],
  maxQueuedBytes: [256, 16 * 1024 * 1024],
};
const directions = ['clientToServer', 'serverToClient'];
function validate(options) {
  if (!options || typeof options !== 'object' || Array.isArray(options))
    throw new Error('Invalid transport fixture configuration');
  for (const [key, value] of Object.entries(options)) {
    const range = ranges[key];
    if (!range || !Number.isFinite(value) || !Number.isInteger(value) ||
        value < range[0] || value > range[1])
      throw new Error(`Invalid transport fixture ${key}`);
  }
  return options;
}
function counters() {
  return { bytesIn: 0, bytesOut: 0, discardedBytes: 0, queuedBytes: 0,
    peakQueuedBytes: 0, aggregatePeakQueuedBytes: 0, fragments: 0 };
}

// This transform changes when TCP bytes arrive, never their content or order.
// Source.pipe supplies backpressure; write() also enforces a hard payload cap
// if a caller ignores that signal or lowers the limit while a queue is active.
class TransportTransform extends Transform {
  constructor(controller, direction, reset) {
    super({ highWaterMark: 16 * 1024 });
    this.controller = controller;
    this.direction = direction;
    this.resetPair = reset;
    this.activeChunk = null;
    this.timer = null;
    this.scheduleVersion = 0;
    this.waitingRead = false;
    this.lastQueued = 0;
  }
  get config() { return this.controller.configs[this.direction]; }
  queued() {
    if (this.destroyed) return 0;
    const active = this.activeChunk;
    return Math.max(0, this.writableLength - (active?.chunk.length ?? 0)) +
      (active ? active.chunk.length - active.offset : 0) + this.readableLength;
  }
  measure() {
    const value = this.queued();
    const stats = this.controller.stats[this.direction];
    stats.queuedBytes += value - this.lastQueued;
    stats.peakQueuedBytes = Math.max(stats.peakQueuedBytes, value);
    stats.aggregatePeakQueuedBytes = Math.max(stats.aggregatePeakQueuedBytes, stats.queuedBytes);
    this.lastQueued = value;
    return value;
  }
  write(chunk, encoding, callback) {
    const size = Buffer.isBuffer(chunk) ? chunk.length
      : Buffer.byteLength(chunk, typeof encoding === 'string' ? encoding : undefined);
    const stats = this.controller.stats[this.direction];
    stats.bytesIn += size;
    if (!this.destroyed && this.queued() + size > this.config.maxQueuedBytes) {
      stats.discardedBytes += size;
      this.resetPair('queue-overflow');
      if (typeof encoding === 'function') encoding();
      else if (callback) callback();
      return false;
    }
    const result = super.write(chunk, encoding, callback);
    this.measure();
    return result;
  }
  _transform(chunk, encoding, callback) {
    this.activeChunk = { chunk, offset: 0, first: true, callback };
    this.measure();
    this.schedule();
  }
  schedule() {
    const active = this.activeChunk;
    if (!active || this.destroyed || this.waitingRead || this.timer) return;
    const config = this.config;
    const length = Math.min(config.fragmentBytes, active.chunk.length - active.offset);
    const jitter = active.first && config.jitterMs
      ? (this.controller.random() * 2 - 1) * config.jitterMs : 0;
    const latency = active.first ? Math.max(0, config.latencyMs + jitter) : 0;
    const rate = config.bytesPerSecond ? length * 1000 / config.bytesPerSecond : 0;
    const delay = Math.ceil(latency + rate);
    const version = ++this.scheduleVersion;
    const deliver = () => {
      if (this.destroyed || version !== this.scheduleVersion || !this.activeChunk) return;
      this.timer = null;
      const current = this.activeChunk;
      const piece = current.chunk.subarray(current.offset, current.offset + length);
      current.offset += piece.length;
      current.first = false;
      const stats = this.controller.stats[this.direction];
      stats.bytesOut += piece.length;
      ++stats.fragments;
      const ready = this.push(piece);
      this.measure();
      if (current.offset === current.chunk.length) {
        this.activeChunk = null;
        current.callback();
        this.measure();
      } else {
        this.waitingRead = !ready;
        this.schedule();
      }
    };
    if (delay) this.timer = setTimeout(deliver, delay);
    else queueMicrotask(deliver);
  }
  _read(size) {
    super._read(size);
    if (this.waitingRead) {
      this.waitingRead = false;
      this.schedule();
    }
    this.measure();
  }
  reconfigure() {
    if (this.queued() > this.config.maxQueuedBytes) {
      this.resetPair('queue-overflow');
      return;
    }
    clearTimeout(this.timer);
    this.timer = null;
    ++this.scheduleVersion;
    this.schedule();
  }
  _destroy(error, callback) {
    clearTimeout(this.timer);
    this.timer = null;
    ++this.scheduleVersion;
    this.controller.stats[this.direction].queuedBytes -= this.lastQueued;
    this.lastQueued = 0;
    this.activeChunk = null;
    callback(error);
  }
}

export function createNetworkFixture(options = {}) {
  let randomState = 0x619ab7;
  const pairs = new Set();
  const controller = {
    configs: Object.fromEntries(directions.map((name) => [name, { ...defaults }])),
    stats: { opened: 0, resets: 0, forcedResets: 0, saturations: 0,
      clientToServer: counters(), serverToClient: counters() },
    random() {
      randomState ^= randomState << 13;
      randomState ^= randomState >>> 17;
      randomState ^= randomState << 5;
      return (randomState >>> 0) / 0x100000000;
    },
    set(next = {}) {
      if (!next || typeof next !== 'object' || Array.isArray(next))
        throw new Error('Invalid transport fixture configuration');
      const common = Object.fromEntries(Object.entries(next).filter(([key]) => !directions.includes(key)));
      validate(common);
      const updated = {};
      for (const name of directions)
        updated[name] = { ...controller.configs[name], ...common, ...validate(next[name] ?? {}) };
      controller.configs = updated;
      for (const pair of pairs) for (const stream of pair.streams) stream.reconfigure();
      return controller.snapshot();
    },
    pipe(client, upstream, head = Buffer.alloc(0)) {
      const pair = { streams: [], closed: false };
      const close = (reason, counted = true) => {
        if (pair.closed) return;
        pair.closed = true;
        pairs.delete(pair);
        if (counted) {
          ++controller.stats.resets;
          if (reason === 'queue-overflow') ++controller.stats.saturations;
          else ++controller.stats.forcedResets;
        }
        for (const stream of pair.streams) stream.destroy();
        client.destroy();
        upstream.destroy();
      };
      const outgoing = new TransportTransform(controller, 'clientToServer', close);
      const incoming = new TransportTransform(controller, 'serverToClient', close);
      pair.streams = [outgoing, incoming];
      pair.close = close;
      pairs.add(pair);
      ++controller.stats.opened;
      for (const stream of pair.streams) stream.on('error', () => close('stream-error'));
      client.once('close', () => close('peer-close', false));
      upstream.once('close', () => close('peer-close', false));
      client.once('error', () => close('socket-error'));
      upstream.once('error', () => close('socket-error'));
      outgoing.pipe(upstream);
      if (head.length) outgoing.write(head);
      client.pipe(outgoing);
      upstream.pipe(incoming).pipe(client);
    },
    reset(reason = 'forced-loss') {
      for (const pair of [...pairs]) pair.close(reason);
      return controller.snapshot();
    },
    close() {
      for (const pair of [...pairs]) pair.close('fixture-close', false);
    },
    snapshot() {
      return structuredClone({ ...controller.stats, active: pairs.size, config: controller.configs });
    },
  };
  controller.set(options);
  return controller;
}
