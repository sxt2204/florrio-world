import { gameIcon, mapName, rarities } from './game-icons.js';

export function createSpawnEditor({ api, message, getMobs, choose }) {
  const $ = (id) => document.getElementById(id);
  const canvas = $('spawn-canvas');
  const context = canvas.getContext('2d');
  const view = { x: 0, y: 0, scale: 1, fit: 1, width: 1, height: 1 };
  let map = null;
  let walls = null;
  let point = null;
  let item = null;
  let maxCount = 100;
  let busy = false;
  let sending = false;
  let request = 0;
  let frame = 0;
  let lastSpawn = [];
  let drag = null;
  const pointers = new Map();

  function worldAt(x, y) {
    return { x: (x - view.x) / view.scale, y: (y - view.y) / view.scale };
  }
  function inside(position) {
    const bounds = map?.bounds;
    return bounds && Number.isFinite(position?.x) && Number.isFinite(position?.y) &&
      position.x >= bounds.minX && position.x <= bounds.maxX &&
      position.y >= bounds.minY && position.y <= bounds.maxY;
  }
  function updateSubmit() {
    $('spawn-submit').disabled = sending || busy || !map || !inside(point) || !item;
    $('spawn-submit').textContent = sending ? '正在生成…' : '刷怪';
  }
  function selectPoint(position, syncInputs = true) {
    point = position;
    if (syncInputs) {
      $('spawn-x').value = position ? position.x.toFixed(1) : '';
      $('spawn-y').value = position ? position.y.toFixed(1) : '';
    }
    $('map-position').textContent = position ?
      `X ${position.x.toFixed(1)}  Y ${position.y.toFixed(1)}` : '尚未选择坐标';
    updateSubmit();
    redraw();
  }
  function redraw() {
    if (!frame) frame = requestAnimationFrame(draw);
  }
  function draw() {
    frame = 0;
    const ratio = Math.min(devicePixelRatio || 1, 2);
    context.setTransform(ratio, 0, 0, ratio, 0, 0);
    context.clearRect(0, 0, view.width, view.height);
    context.fillStyle = '#dce5e4';
    context.fillRect(0, 0, view.width, view.height);
    if (!map) return;
    const bounds = map.bounds;
    context.save();
    context.translate(view.x, view.y);
    context.scale(view.scale, view.scale);
    const colors = map.id.startsWith('ocean') ? ['#84b8c6', '#436b7b'] :
      /desert|pyramid/.test(map.id) ? ['#e8d297', '#a9915a'] :
      /hel|factory|sewer/.test(map.id) ? ['#b1b7b5', '#5e6e69'] :
      ['#b8d7a8', '#587b59'];
    context.fillStyle = colors[0];
    context.fillRect(bounds.minX, bounds.minY, bounds.maxX - bounds.minX, bounds.maxY - bounds.minY);
    const spacing = map.tileSize * Math.max(1, Math.ceil(25 / (map.tileSize * view.scale)));
    const left = Math.max(bounds.minX, worldAt(0, 0).x);
    const top = Math.max(bounds.minY, worldAt(0, 0).y);
    const right = Math.min(bounds.maxX, worldAt(view.width, view.height).x);
    const bottom = Math.min(bounds.maxY, worldAt(view.width, view.height).y);
    context.beginPath();
    for (let x = Math.ceil(left / spacing) * spacing; x < right; x += spacing) {
      context.moveTo(x, top);
      context.lineTo(x, bottom);
    }
    for (let y = Math.ceil(top / spacing) * spacing; y < bottom; y += spacing) {
      context.moveTo(left, y);
      context.lineTo(right, y);
    }
    context.strokeStyle = '#ffffff30';
    context.lineWidth = 1 / view.scale;
    context.stroke();
    context.fillStyle = colors[1];
    context.fill(walls);
    context.restore();
    const marker = (position, color, radius) => {
      context.beginPath();
      context.arc(position.x * view.scale + view.x, position.y * view.scale + view.y, radius, 0, Math.PI * 2);
      context.fillStyle = color;
      context.fill();
      context.strokeStyle = '#fff';
      context.lineWidth = 1.5;
      context.stroke();
    };
    for (const checkpoint of map.checkpoints) marker(checkpoint, '#e4a51d', 4);
    for (const warp of map.warps) marker(warp, '#6552ac', 4);
    marker(map.spawn, '#f9fcfa', 5);
    for (const position of lastSpawn) marker(position, '#d35745', 4);
    if (point) {
      const x = point.x * view.scale + view.x;
      const y = point.y * view.scale + view.y;
      context.strokeStyle = '#fff';
      context.lineWidth = 4;
      for (const stroke of ['#fff', '#a32e36']) {
        context.strokeStyle = stroke;
        context.beginPath();
        context.arc(x, y, 8, 0, Math.PI * 2);
        context.moveTo(x - 14, y);
        context.lineTo(x + 14, y);
        context.moveTo(x, y - 14);
        context.lineTo(x, y + 14);
        context.stroke();
        context.lineWidth = 2;
      }
    }
    $('map-scale').value = `${Math.round(view.scale / view.fit * 100)}%`;
  }
  function fit() {
    if (!map) return;
    const { minX, minY, maxX, maxY } = map.bounds;
    view.fit = Math.min((view.width - 32) / (maxX - minX), (view.height - 32) / (maxY - minY));
    view.scale = view.fit;
    view.x = view.width / 2 - (minX + maxX) / 2 * view.scale;
    view.y = view.height / 2 - (minY + maxY) / 2 * view.scale;
    redraw();
  }
  function zoom(factor, x = view.width / 2, y = view.height / 2) {
    if (!map) return;
    const position = worldAt(x, y);
    view.scale = Math.max(view.fit, Math.min(view.fit * 48, view.scale * factor));
    view.x = x - position.x * view.scale;
    view.y = y - position.y * view.scale;
    redraw();
  }
  function resize() {
    const bounds = canvas.getBoundingClientRect();
    if (!bounds.width || !bounds.height) return;
    const center = worldAt(view.width / 2, view.height / 2);
    const magnification = view.scale / view.fit;
    view.width = bounds.width;
    view.height = bounds.height;
    const ratio = Math.min(devicePixelRatio || 1, 2);
    canvas.width = Math.round(bounds.width * ratio);
    canvas.height = Math.round(bounds.height * ratio);
    fit();
    if (magnification > 1) {
      view.scale = view.fit * magnification;
      view.x = view.width / 2 - center.x * view.scale;
      view.y = view.height / 2 - center.y * view.scale;
    }
    redraw();
  }
  new ResizeObserver(resize).observe(canvas);
  $('map-zoom-in').addEventListener('click', () => zoom(1.5));
  $('map-zoom-out').addEventListener('click', () => zoom(1 / 1.5));
  $('map-fit').addEventListener('click', fit);
  canvas.addEventListener('wheel', (event) => {
    event.preventDefault();
    const bounds = canvas.getBoundingClientRect();
    zoom(Math.exp(-Math.max(-300, Math.min(300, event.deltaY)) * 0.002),
      event.clientX - bounds.left, event.clientY - bounds.top);
  }, { passive: false });
  canvas.addEventListener('keydown', (event) => {
    if (event.key === '+' || event.key === '=') zoom(1.5);
    else if (event.key === '-') zoom(1 / 1.5);
    else if (event.key === '0') fit();
    else return;
    event.preventDefault();
  });
  const local = (event) => {
    const bounds = canvas.getBoundingClientRect();
    return { x: event.clientX - bounds.left, y: event.clientY - bounds.top };
  };
  canvas.addEventListener('pointerdown', (event) => {
    if (!map || event.button !== 0) return;
    canvas.setPointerCapture(event.pointerId);
    const position = local(event);
    pointers.set(event.pointerId, position);
    drag = { start: position, previous: position, moved: pointers.size > 1 };
  });
  canvas.addEventListener('pointermove', (event) => {
    if (!pointers.has(event.pointerId)) return;
    const previous = pointers.get(event.pointerId);
    const position = local(event);
    if (pointers.size === 2) {
      const other = [...pointers.entries()].find(([id]) => id !== event.pointerId)[1];
      const before = Math.hypot(previous.x - other.x, previous.y - other.y);
      const after = Math.hypot(position.x - other.x, position.y - other.y);
      if (before > 0) zoom(after / before, (position.x + other.x) / 2, (position.y + other.y) / 2);
      drag.moved = true;
    } else {
      if (Math.hypot(position.x - drag.start.x, position.y - drag.start.y) > 5) drag.moved = true;
      if (drag.moved) {
        view.x += position.x - previous.x;
        view.y += position.y - previous.y;
      }
    }
    pointers.set(event.pointerId, position);
    canvas.classList.toggle('dragging', drag.moved);
    redraw();
  });
  function release(event) {
    if (!pointers.has(event.pointerId)) return;
    if (event.type === 'pointerup' && !drag.moved) {
      const position = local(event);
      const candidate = worldAt(position.x, position.y);
      if (inside(candidate)) selectPoint(candidate);
    }
    pointers.delete(event.pointerId);
    if (!pointers.size) drag = null;
    canvas.classList.remove('dragging');
  }
  canvas.addEventListener('pointerup', release);
  canvas.addEventListener('pointercancel', release);
  canvas.addEventListener('lostpointercapture', release);
  for (const id of ['spawn-x', 'spawn-y']) $(id).addEventListener('input', () => {
    const x = $('spawn-x').valueAsNumber;
    const y = $('spawn-y').valueAsNumber;
    selectPoint(Number.isFinite(x) && Number.isFinite(y) ? { x, y } : null, false);
  });

  async function loadMap() {
    const current = ++request;
    busy = true;
    map = null;
    walls = null;
    lastSpawn = [];
    selectPoint(null);
    $('spawn-fields').disabled = true;
    $('map-empty').hidden = false;
    $('map-empty').textContent = '正在加载地图…';
    $('spawn-map-name').textContent = '';
    $('map-dimensions').textContent = '';
    message('');
    try {
      const result = await api('maps/' + encodeURIComponent($('spawn-map').value));
      if (current !== request) return;
      map = result;
      walls = new Path2D();
      for (const polygon of map.walls) {
        polygon.forEach(([x, y], index) => index ? walls.lineTo(x, y) : walls.moveTo(x, y));
        walls.closePath();
      }
      for (const [axis, minimum, maximum] of [
        ['x', map.bounds.minX, map.bounds.maxX], ['y', map.bounds.minY, map.bounds.maxY],
      ]) {
        $(`spawn-${axis}`).min = minimum;
        $(`spawn-${axis}`).max = maximum;
      }
      $('spawn-map-name').textContent = mapName(map.id);
      $('map-dimensions').textContent =
        `${Math.round(map.bounds.maxX - map.bounds.minX)} \u00d7 ${Math.round(map.bounds.maxY - map.bounds.minY)}`;
      $('map-empty').hidden = true;
      $('spawn-fields').disabled = false;
      resize();
      fit();
    } catch (error) {
      if (current === request) {
        $('map-empty').textContent = '地图加载失败';
        message(error.message, true);
      }
    } finally {
      if (current === request) {
        busy = false;
        updateSubmit();
        redraw();
      }
    }
  }
  async function load(force = false) {
    if (busy || sending || (map && !force)) return;
    busy = true;
    updateSubmit();
    try {
      const data = await api('maps');
      maxCount = data.maxSpawnCount;
      const selected = $('spawn-map').value;
      $('spawn-map').replaceChildren(...data.maps.map((definition) => {
        const option = document.createElement('option');
        option.value = definition.id;
        option.textContent = `${mapName(definition.id)} \u00b7 ${definition.id}`;
        return option;
      }));
      if (data.maps.some((definition) => definition.id === selected)) $('spawn-map').value = selected;
      $('spawn-map').disabled = !data.maps.length;
      if (!item && getMobs().length) {
        const first = getMobs()[0];
        setItem({ type: first.type, rarity: first.rarities[0], count: 1 });
      }
      if (data.maps.length) await loadMap();
      else {
        $('map-empty').textContent = '暂无可用地图';
        $('spawn-fields').disabled = true;
      }
    } catch (error) {
      message(error.message, true);
      $('map-empty').textContent = '地图加载失败';
    } finally {
      busy = false;
      updateSubmit();
    }
  }
  function setItem(value) {
    item = { ...value };
    const definition = getMobs().find((mob) => mob.type === item.type);
    const tile = gameIcon('mobs', item, definition);
    tile.addEventListener('click', choose);
    $('spawn-mob').replaceChildren(tile);
    $('spawn-mob-name').textContent = `${rarities[item.rarity]} ${definition.name}`;
    updateSubmit();
  }
  $('spawn-map').addEventListener('change', loadMap);
  $('choose-spawn-mob').addEventListener('click', choose);
  $('spawn-form').addEventListener('submit', async (event) => {
    event.preventDefault();
    if (sending || busy || !inside(point) || !item) return;
    const selected = map;
    sending = true;
    $('spawn-map').disabled = true;
    $('spawn-fields').disabled = true;
    updateSubmit();
    message('');
    try {
      const result = await api('spawn', {
        method: 'POST',
        body: JSON.stringify({ map: selected.id, revision: selected.revision, ...item, ...point }),
      });
      lastSpawn = result.positions;
      message(`已在 ${mapName(selected.id)} 生成 ${result.spawned} / ${result.requested} 个怪物。`);
      redraw();
    } catch (error) {
      message(error.message, true);
    } finally {
      sending = false;
      $('spawn-map').disabled = false;
      $('spawn-fields').disabled = false;
      updateSubmit();
    }
  });
  return {
    load,
    setItem,
    get item() { return item; },
    get maxCount() { return maxCount; },
    get loading() { return busy || sending; },
  };
}
