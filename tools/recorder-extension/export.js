import { getSession, records, videoChunk } from './database.js';

const encoder = new TextEncoder();
export function tarHeader(name, size, modifiedAt) {
  if (encoder.encode(name).length > 100 || size > 0o77777777777) throw new Error('TAR 文件名称或体积超出 USTAR 限制');
  const header = new Uint8Array(512);
  const write = (offset, value) => header.set(encoder.encode(value), offset);
  write(0, name);
  write(100, '0000644\0');
  write(108, '0000000\0');
  write(116, '0000000\0');
  write(124, size.toString(8).padStart(11, '0') + '\0');
  write(136, Math.floor(modifiedAt / 1000).toString(8).padStart(11, '0') + '\0');
  write(148, '        ');
  write(156, '0');
  write(257, 'ustar\0');
  write(263, '00');
  const checksum = header.reduce((sum, byte) => sum + byte, 0);
  write(148, checksum.toString(8).padStart(6, '0') + '\0 ');
  return header;
}

// The sink can be a FileSystemWritableFileStream or an in-memory test sink.
export async function exportRecording(id, sink, progress = () => {}) {
  const session = await getSession(id);
  if (!session) throw new Error('录制不存在');
  if (['recording', 'stopping'].includes(session.status)) throw new Error('请停止录制后再导出');
  const write = value => sink.write(value);
  const padding = async size => {
    if (size % 512) await write(new Uint8Array(512 - size % 512));
  };
  async function textFile(name, text) {
    const data = encoder.encode(text);
    await write(tarHeader(name, data.length, session.startedAt));
    await write(data);
    await padding(data.length);
  }
  await textFile('metadata.json', JSON.stringify(session, null, 2) + '\n');
  await textFile('FORMAT.txt', [
    'florrio-recording-v1',
    'events.ndjson: one JSON event per line, ordered by sequence (commit/arrival order).',
    'receivedAt/relativeMs: extension reception time; canvas wallTimeMs: performance.timeOrigin + performance.now().',
    'CDP params.timestamp is monotonic seconds; handshake wallTime/timestamp pairs map it to epoch time.',
    'WebSocket params.response.payloadData: UTF-8 for opcode=1; base64 otherwise. Original CDP data is preserved.',
    'websocket-api-send: independent outbound API evidence; payloadData is always base64, split by part/parts.',
    'Group API parts by target + executionContextId + apiSocketId + sendOrdinal; concatenate decoded bytes by part.',
    'CDP may omit outgoing Blob bytes; use websocket-api-send for the complete submitted outbound payload.',
    'connection = debugger child session ID (or page) + requestId. Multiple workers/frames may have the same requestId.',
    'canvas/*.webm: concatenate chunks by index. Independent video segments rotate on resize and every 30 seconds.',
    'Video start/stop, dimensions, mimeType, complete and chunk counts are in metadata.videos.',
    'Video is sampled/lossy. This is not a packet capture of TCP/TLS or a canvas draw-call trace.',
    'Interrupted/incomplete videos and error/gap events must be considered when interpreting evidence.',
    'Capture can contain private gameplay, handshake headers and auth data; review before sharing.',
    '',
  ].join('\n'));
  // Two bounded-memory passes give TAR the exact NDJSON byte count before writing its header.
  let logSize = 0;
  for await (const event of records(id)) logSize += encoder.encode(JSON.stringify(event) + '\n').length;
  await write(tarHeader('events.ndjson', logSize, session.startedAt));
  let buffer = '', count = 0;
  for await (const event of records(id)) {
    buffer += JSON.stringify(event) + '\n';
    if (++count % 200 === 0) { await write(encoder.encode(buffer)); buffer = ''; }
  }
  if (buffer) await write(encoder.encode(buffer));
  await padding(logSize);
  for (const video of Object.values(session.videos)) {
    if (!video.bytes) continue;
    progress(video.file);
    await write(tarHeader(video.file, video.bytes, session.startedAt));
    let size = 0;
    for (let index = 0; index < video.chunks; index++) {
      const blob = await videoChunk(id, video.videoId, index);
      if (!blob) throw new Error(`视频分块缺失: ${video.videoId}/${index}`);
      size += blob.size;
      await write(new Uint8Array(await blob.arrayBuffer()));
    }
    if (size !== video.bytes) throw new Error(`视频分块体积不匹配: ${video.videoId}`);
    await padding(size);
  }
  await write(new Uint8Array(1024));
}
