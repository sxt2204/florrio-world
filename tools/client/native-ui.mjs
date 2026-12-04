// Follow labels through the original cached canvases. This observer calls every
// native drawing method unchanged and never adds pixels or writes client memory.
export function installNativeUiObserver() {
  if (window.__worldNativeUi) return;
  const cached = new WeakMap();
  const rendered = new Map();
  const point = (matrix, x, y) => ({
    x: matrix.a * x + matrix.c * y + matrix.e,
    y: matrix.b * x + matrix.d * y + matrix.f,
  });
  const record = (canvas, text, x, y, alpha) => {
    if (canvas.id === 'canvas') {
      if (alpha < 0.1) return;
      const rect = canvas.getBoundingClientRect();
      rendered.set(text, {
        text, x: rect.x + x * rect.width / canvas.width,
        y: rect.y + y * rect.height / canvas.height, at: performance.now(), alpha,
      });
    } else {
      const labels = cached.get(canvas) ?? new Map();
      labels.set(text, { text, x, y });
      cached.set(canvas, labels);
    }
  };
  const fillText = CanvasRenderingContext2D.prototype.fillText;
  CanvasRenderingContext2D.prototype.fillText = function(text, x, y, ...rest) {
    const result = fillText.call(this, text, x, y, ...rest);
    const value = String(text);
    const metrics = this.measureText(value);
    const center = point(this.getTransform(),
      x + (metrics.actualBoundingBoxRight - metrics.actualBoundingBoxLeft) / 2,
      y + (metrics.actualBoundingBoxDescent - metrics.actualBoundingBoxAscent) / 2);
    record(this.canvas, value, center.x, center.y, this.globalAlpha);
    return result;
  };
  const drawImage = CanvasRenderingContext2D.prototype.drawImage;
  CanvasRenderingContext2D.prototype.drawImage = function(source, ...args) {
    const result = drawImage.call(this, source, ...args);
    const labels = cached.get(source);
    if (!labels || this.globalAlpha < 0.1) return result;
    const [sx, sy, sw, sh, dx, dy, dw, dh] = args.length === 8 ? args
      : [0, 0, source.width, source.height, args[0], args[1],
        args.length === 4 ? args[2] : source.width,
        args.length === 4 ? args[3] : source.height];
    for (const label of labels.values()) {
      if (label.x < sx || label.x > sx + sw || label.y < sy || label.y > sy + sh) continue;
      const center = point(this.getTransform(),
        dx + (label.x - sx) * dw / sw, dy + (label.y - sy) * dh / sh);
      record(this.canvas, label.text, center.x, center.y, this.globalAlpha);
    }
    return result;
  };
  window.__worldNativeUi = { rendered };
}

export async function observeNativeUi(page) {
  await page.context().addInitScript(installNativeUiObserver);
  await page.evaluate(installNativeUiObserver);
}

export const readNativeUi = (page, maxAge = 500) => page.evaluate(maxAge =>
  Array.from(window.__worldNativeUi?.rendered.values() ?? [])
    .filter(label => performance.now() - label.at < maxAge), maxAge);

// Level 50+ guests see the original ten-second Passkey prompt. Wait for its
// enabled "Skip" label, then click the label's observed viewport coordinates.
export async function skipNativePasskey(page, { timeout = 18000, expectPrompt = false } = {}) {
  const started = Date.now();
  const countdown = [];
  const clicks = [];
  let labels = [];
  while (Date.now() - started < timeout) {
    labels = await readNativeUi(page);
    const skip = labels.find(label => label.text === 'Skip');
    for (const label of labels.filter(label => /^Skip \(\d+\)$/.test(label.text))) {
      if (!countdown.includes(label.text)) countdown.push(label.text);
    }
    if (skip && (!clicks.length || Date.now() - clicks.at(-1).at >= 500)) {
      await page.mouse.move(skip.x, skip.y);
      await page.evaluate(() => new Promise(resolve =>
        requestAnimationFrame(() => requestAnimationFrame(resolve))));
      await page.mouse.click(skip.x, skip.y, { delay: 60 });
      clicks.push({ x: skip.x, y: skip.y, at: Date.now() });
    }
    const prompt = labels.some(label => /^Skip(?: \(\d+\))?$/.test(label.text) ||
      label.text === 'Add a Passkey to keep playing');
    if (!prompt && (!expectPrompt || clicks.length > 0) && Date.now() - started >= 750 &&
        labels.some(label => label.text === 'Ready' ||
        label.text === 'This pretty little flower is called...' || /^Lvl /.test(label.text))) {
      return { skipped: clicks.length > 0, countdown, clicks, elapsedMs: Date.now() - started };
    }
    await page.waitForTimeout(50);
  }
  throw new Error(`Original Passkey Skip did not reach the title/world: ${JSON.stringify(labels)}`);
}
