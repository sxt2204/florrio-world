// Serialized into the HTML shell so recovery never depends on the CDN itself.
export function installCdnFallback(prefix) {
  const idleMs = 10_000;
  const maximumMs = 60_000;
  const document = window.document;
  const pageOrigin = new URL(window.location.href).origin;
  let recovering = false;

  function isCdn(value) {
    if (!value) return false;
    const url = new URL(value, window.location.href);
    if (url.origin === pageOrigin && url.pathname.startsWith('/world/')) return false;
    return url.href.startsWith(prefix);
  }

  function recover() {
    if (recovering) return;
    recovering = true;
    // A query flag also works when the browser refuses cookies. Keep account
    // links and navigation state intact, and never reload an origin-only page.
    try {
      document.cookie = 'world_cdn_fallback=1; Path=/; Max-Age=300; SameSite=Lax';
    } catch {}
    const url = new URL(window.location.href);
    url.searchParams.set('__world_cdn', 'off');
    window.location.replace(url.href);
  }

  function deadline(onTimeout = recover) {
    let idle;
    let stopped = false;
    const maximum = window.setTimeout(onTimeout, maximumMs);
    function progress() {
      if (stopped) return;
      window.clearTimeout(idle);
      idle = window.setTimeout(onTimeout, idleMs);
    }
    progress();
    return {
      progress,
      stop() {
        stopped = true;
        window.clearTimeout(idle);
        window.clearTimeout(maximum);
      },
    };
  }

  const watched = new WeakMap();
  const completed = new WeakSet();
  const lazy = new WeakSet();
  const intersection = new IntersectionObserver((entries) => {
    for (const { target, isIntersecting } of entries) {
      if (!isIntersecting) continue;
      intersection.unobserve(target);
      watch(target, true);
    }
  });

  function watch(element, visible = false) {
    const url = element.src || element.href;
    if (!isCdn(url) || completed.has(element) || watched.has(element)) return;
    if (!['SCRIPT', 'LINK', 'IMG'].includes(element.tagName)) return;
    if (element.tagName === 'LINK' && !element.relList.contains('stylesheet')) return;
    if (element.tagName === 'IMG' && element.complete && element.naturalWidth) return;
    if (element.tagName === 'IMG' && element.loading === 'lazy' && !visible) {
      if (!lazy.has(element)) {
        lazy.add(element);
        intersection.observe(element);
      }
      return;
    }
    const timer = deadline();
    watched.set(element, timer);
    const finish = () => {
      timer.stop();
      watched.delete(element);
      completed.add(element);
    };
    element.addEventListener('load', finish, { once: true });
    element.addEventListener(
      'error',
      () => {
        finish();
        recover();
      },
      { once: true },
    );
  }
  // Map tiles are decoded off-DOM, so their loader registers them explicitly.
  window.__worldCdnWatch = watch;
  window.addEventListener(
    'error',
    (event) => {
      if (isCdn(event.target?.src || event.target?.href)) recover();
    },
    true,
  );
  window.addEventListener(
    'load',
    (event) => {
      if (event.target && event.target !== window) {
        watched.get(event.target)?.stop();
        completed.add(event.target);
      }
    },
    true,
  );
  new MutationObserver((records) => {
    for (const record of records) {
      if (record.type === 'attributes') watch(record.target);
      for (const node of record.addedNodes ?? []) {
        if (node.nodeType !== 1) continue;
        watch(node);
        for (const element of node.querySelectorAll('script[src],link[href],img[src]'))
          watch(element);
      }
    }
  }).observe(document.documentElement, {
    childList: true,
    subtree: true,
    attributes: true,
    attributeFilter: ['src', 'href'],
  });

  let fonts;
  document.fonts.addEventListener('loading', () => {
    fonts?.stop();
    fonts = deadline();
  });
  document.fonts.addEventListener('loadingdone', () => fonts?.stop());
  document.fonts.addEventListener('loadingerror', recover);

  const originalFetch = window.fetch;
  window.fetch = async function (input, options) {
    const url = input && typeof input === 'object' && 'url' in input ? input.url : input;
    const method = options?.method ?? input?.method ?? 'GET';
    if (!isCdn(url) || !['GET', 'HEAD'].includes(method.toUpperCase())) {
      return originalFetch.call(this, input, options);
    }
    const signal = options?.signal ?? input?.signal;
    const controller = new AbortController();
    const timer = deadline(() => {
      recover();
      controller.abort();
    });
    const abort = () => {
      stop();
      controller.abort(signal.reason);
    };
    function stop() {
      timer.stop();
      signal?.removeEventListener('abort', abort);
    }
    if (signal?.aborted) abort();
    else signal?.addEventListener('abort', abort, { once: true });
    try {
      const response = await originalFetch.call(this, input, {
        ...options,
        signal: controller.signal,
      });
      if (!response.ok) throw new Error(`CDN resource request failed (${response.status})`);
      timer.progress();
      if (!response.body) {
        stop();
        return response;
      }
      const reader = response.body.getReader();
      let cancelled = false;
      // Preserve streaming Wasm compilation and download progress. If a partial
      // body stalls, restarting the page avoids joining bytes from two versions.
      return new Response(
        new ReadableStream({
          async pull(stream) {
            try {
              const { value, done } = await reader.read();
              if (cancelled) return;
              if (done) {
                stop();
                stream.close();
              } else {
                timer.progress();
                stream.enqueue(value);
              }
            } catch (error) {
              if (cancelled) return;
              stop();
              if (!signal?.aborted) recover();
              stream.error(error);
            }
          },
          cancel(reason) {
            cancelled = true;
            stop();
            return reader.cancel(reason);
          },
        }),
        {
          status: response.status,
          statusText: response.statusText,
          headers: response.headers,
        },
      );
    } catch (error) {
      stop();
      if (!signal?.aborted) recover();
      throw error;
    }
  };
}

export function useOriginAssets(request) {
  return (
    new URL(request.url, 'http://localhost').searchParams.get('__world_cdn') === 'off' ||
    /(?:^|;\s*)world_cdn_fallback=1(?:;|$)/.test(request.headers.cookie ?? '')
  );
}
