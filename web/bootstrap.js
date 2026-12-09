// The original runtime may read cp6_player_id as soon as its script executes.
(() => {
  'use strict';
  async function start() {
    const url = new URL(window.location.href);
    if (url.searchParams.has('token')) {
      const tokens = url.searchParams.getAll('token');
      const token = tokens[0];
      if (tokens.length !== 1 || !/^[0-9a-f]{64}$/.test(token)) {
        throw new Error('Invalid account token.');
      }
      const response = await window.fetch('/world/accounts/verify', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ token }),
        cache: 'no-store',
        credentials: 'omit',
        referrerPolicy: 'no-referrer',
      });
      if (!response.ok) {
        throw new Error(
          response.status === 401
            ? 'Account token not found. Get your login link from /register.'
            : 'Account verification unavailable. Please reload to retry.',
        );
      }
      window.localStorage.setItem('cp6_player_id', token);
      if (window.localStorage.getItem('cp6_player_id') !== token) {
        throw new Error('Unable to save your account token. Please allow local storage.');
      }
      url.searchParams.delete('token');
      window.history.replaceState(null, '', url.pathname + url.search + url.hash);
    }
    const script = window.document.createElement('script');
    script.src = '/client.js';
    script.onerror = () => fail(new Error('Client could not load. Please reload to retry.'));
    window.document.body.appendChild(script);
  }
  function fail(error) {
    window.document.getElementById('loading').style.display = 'none';
    window.document.getElementById('canvas').style.display = 'none';
    const message = window.document.getElementById('errorDialog');
    message.textContent = error.message;
    message.style.display = 'block';
  }
  return start().catch(fail);
})();
