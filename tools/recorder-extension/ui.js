import { deleteSession, listSessions } from './database.js';
import { exportRecording } from './export.js';

const $ = id => document.getElementById(id);
let active = [], busy = false;
const labels = { recording: '录制中', stopping: '收尾中', stopped: '已停止', interrupted: '已中断', error: '发生错误' };
const bytes = n => n < 1024 ? `${n} B` : n < 1024 * 1024 ? `${(n / 1024).toFixed(1)} KiB` : `${(n / 1024 / 1024).toFixed(2)} MiB`;
function notice(text, error = false) { $('notice').textContent = text; $('notice').className = error ? 'error' : ''; }
async function rpc(message) {
  const result = await chrome.runtime.sendMessage(message);
  if (!result?.ok) throw new Error(result?.error || '扩展后台未响应');
  return result;
}
async function action(callback) {
  if (busy) return;
  busy = true;
  try { await callback(); }
  catch (error) { notice(error.message, true); }
  finally { busy = false; await refresh(); }
}
function element(tag, text, className) {
  const node = document.createElement(tag);
  if (text) node.textContent = text;
  if (className) node.className = className;
  return node;
}
function button(label, callback, className = 'secondary') {
  const node = element('button', label, className);
  node.disabled = busy;
  node.onclick = () => { void action(callback); };
  return node;
}
async function exportSession(session) {
  if (!globalThis.showSaveFilePicker) throw new Error('请在 Chrome 的独立管理页中导出');
  // Request a file before any await to retain the button's user activation.
  const handle = await showSaveFilePicker({
    suggestedName: `florrio-${new Date(session.startedAt).toISOString().replaceAll(':', '-')}-${session.id.slice(0, 8)}.tar`,
    types: [{ description: 'florr.io 录制包', accept: { 'application/x-tar': ['.tar'] } }],
  });
  const writable = await handle.createWritable();
  try {
    notice('正在导出时间线…');
    await exportRecording(session.id, writable, file => notice(`正在导出 ${file}`));
    await writable.close();
    notice('已导出录制包');
  } catch (error) { await writable.abort().catch(() => {}); throw error; }
}
async function refresh() {
  try {
    const status = await rpc({ type: 'status' });
    const preferences = await chrome.storage.local.get(['autoRecord']);
    $('auto-record').checked = Boolean(preferences.autoRecord);
    if (status.lastError && !status.lastError.sessionId) notice(status.lastError.message, true);
    active = status.active;
    const tabs = await chrome.tabs.query({ url: ['https://florr.io/*', 'https://*.florr.io/*'] });
    const selected = $('game-tab').value || String(tabs.find(tab => tab.active)?.id || tabs[0]?.id || '');
    $('game-tab').replaceChildren(...tabs.map(tab => {
      const option = element('option', `${tab.id} · ${tab.title || tab.url}`);
      option.value = String(tab.id);
      return option;
    }));
    if (!tabs.length) $('game-tab').append(element('option', '未找到 florr.io 游戏标签页'));
    if (tabs.some(tab => String(tab.id) === selected)) $('game-tab').value = selected;
    $('start').disabled = busy || active.length > 0 || !tabs.length;
    $('mark').disabled = busy || !active.length;
    const sessions = await listSessions();
    $('sessions').replaceChildren();
    if (!sessions.length) $('sessions').append(element('p', '尚无录制。打开游戏后点击“开始录制并刷新游戏”。', 'hint'));
    for (const session of sessions) {
      const current = active.find(item => item.id === session.id);
      const card = element('article', '', 'session');
      const title = element('h3', new Date(session.startedAt).toLocaleString());
      title.append(element('span', current?.stopping ? '收尾中' : labels[session.status], 'tag'));
      card.append(title, element('p', `${session.frameCount} 条双向 CDP 帧 · CDP 载荷 ${bytes(session.networkBytes)} · 出站 API ${bytes(session.apiBytes || 0)} · 视频 ${bytes(session.videoBytes)} · ${Object.keys(session.videos).length} 段`));
      card.append(element('p', session.id, 'hint'));
      const incomplete = Object.values(session.videos).filter(video => !video.complete).length;
      if (session.warningCount || (!current && incomplete)) card.append(element('p', `${session.warningCount} 条错误/缺口记录；${incomplete} 段视频未完成收尾。`, 'warning'));
      if (status.lastError?.sessionId === session.id) card.append(element('p', status.lastError.message, 'warning'));
      const actions = element('div', '', 'actions');
      if (current) actions.append(button('停止并保存', async () => {
        notice('正在等待最后的视频分块写入…');
        await rpc({ type: 'stop', sessionId: session.id });
        notice('已保存，可以导出');
      }));
      else {
        actions.append(button('导出 TAR', () => exportSession(session)));
        actions.append(button('删除', async () => {
          if (confirm('删除这份本地录制？请先确认已导出需要保留的数据。')) await deleteSession(session.id);
        }, 'danger'));
      }
      card.append(actions);
      $('sessions').append(card);
    }
  } catch (error) { notice(error.message, true); }
}
$('start').onclick = () => { void action(async () => {
  await rpc({ type: 'start', tabId: Number($('game-tab').value), settings: {
    fps: Number($('fps').value), videoBitsPerSecond: Number($('bitrate').value),
  } });
  notice('录制已开始，游戏正在刷新');
}); };
$('mark').onclick = () => { void action(async () => {
  if (!$('marker').value.trim()) throw new Error('请填写场景标记');
  await rpc({ type: 'marker', sessionId: active[0]?.id, text: $('marker').value.trim() });
  $('marker').value = '';
  notice('已添加场景标记');
}); };
$('library').onclick = () => { void chrome.tabs.create({ url: chrome.runtime.getURL('ui.html') }); };
$('auto-record').onchange = () => {
  void chrome.storage.local.set({ autoRecord: $('auto-record').checked });
};
$('refresh').onclick = () => { void refresh(); };
void refresh();
setInterval(() => { if (!busy) void refresh(); }, 2000);
