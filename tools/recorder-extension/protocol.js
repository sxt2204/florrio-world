export const FORMAT = 'florrio-recording-v1';
export const WS_METHODS = new Set([
  'Network.webSocketCreated', 'Network.webSocketWillSendHandshakeRequest',
  'Network.webSocketHandshakeResponseReceived', 'Network.webSocketFrameSent',
  'Network.webSocketFrameReceived', 'Network.webSocketFrameError', 'Network.webSocketClosed',
]);

export function allowedUrl(value) {
  try {
    const url = new URL(value);
    return url.protocol === 'https:' &&
      (url.hostname === 'florr.io' || url.hostname.endsWith('.florr.io'));
  } catch { return false; }
}

export function settings(value = {}) {
  const number = (key, fallback, min, max) => {
    const n = Number(value[key] ?? fallback);
    if (!Number.isFinite(n) || n < min || n > max) throw new Error(`${key} 超出范围`);
    return n;
  };
  return {
    fps: number('fps', 30, 1, 60),
    videoBitsPerSecond: number('videoBitsPerSecond', 6000000, 100000, 30000000),
  };
}

export function base64Bytes(data) {
  return Uint8Array.from(atob(data), (char) => char.charCodeAt(0));
}

// Preserve the original CDP event, including timestamps and handshake headers.
// CDP supplies UTF-8 text for opcode 1 and base64 for other opcodes.
export function networkRecord(source, method, params, receivedAt = Date.now()) {
  const target = source.sessionId || 'page';
  const record = {
    kind: 'websocket', method, receivedAt, target,
    connection: `${target}:${params.requestId}`, params,
  };
  if (method === 'Network.webSocketFrameSent' || method === 'Network.webSocketFrameReceived') {
    const frame = params.response;
    record.direction = method.endsWith('Sent') ? 'client-to-server' : 'server-to-client';
    record.encoding = frame.opcode === 1 ? 'utf8' : 'base64';
    record.byteLength = frame.opcode === 1
      ? new TextEncoder().encode(frame.payloadData).byteLength
      : base64Bytes(frame.payloadData).byteLength;
  }
  return record;
}
