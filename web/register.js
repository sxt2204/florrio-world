(() => {
  'use strict';
  const form = document.getElementById('account-form');
  const username = document.getElementById('username');
  const password = document.getElementById('password');
  const submit = document.getElementById('submit');
  const error = document.getElementById('form-error');
  const result = document.getElementById('result');
  const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
  const loginUrl = document.getElementById('login-url');
  let mode = 'register';
  let pending = false;

  const errors = {
    'invalid-name': '用户名不符合命名规则。',
    'invalid-password': '密码长度须为 8–128 个 UTF-8 字节。',
    'name-taken': '该用户名已被使用，请更换用户名。',
    'invalid-credentials': '用户名或密码错误。',
    'too-many-requests': '请求较多，请稍后重试。',
    'account-unavailable': '账号服务暂时不可用，请稍后重试。',
  };

  function reset() {
    result.hidden = true;
    error.hidden = true;
    document.getElementById('account-token').value = '';
    loginUrl.value = '';
    document.getElementById('enter-game').href = '/';
    document.getElementById('copy-status').textContent = '';
  }
  function setMode(next) {
    if (pending) return;
    mode = next;
    reset();
    for (const tab of tabs) {
      const selected = tab.dataset.mode === mode;
      tab.setAttribute('aria-selected', String(selected));
      tab.tabIndex = selected ? 0 : -1;
    }
    document.getElementById('account-panel').setAttribute('aria-labelledby', `${mode}-tab`);
    password.autocomplete = mode === 'register' ? 'new-password' : 'current-password';
    password.value = '';
    submit.textContent = mode === 'register' ? '注册账号' : '查询 Token';
  }
  for (const tab of tabs) {
    tab.addEventListener('click', () => setMode(tab.dataset.mode));
    tab.addEventListener('keydown', (event) => {
      if (!['ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key) || pending) return;
      event.preventDefault();
      const next =
        event.key === 'Home'
          ? tabs[0]
          : event.key === 'End'
            ? tabs[1]
            : tabs.find((item) => item !== tab);
      setMode(next.dataset.mode);
      next.focus();
    });
  }
  for (const input of [username, password]) input.addEventListener('input', reset);
  document.getElementById('show-password').addEventListener('click', (event) => {
    const shown = password.type === 'password';
    password.type = shown ? 'text' : 'password';
    event.currentTarget.textContent = shown ? '隐藏' : '显示';
    event.currentTarget.setAttribute('aria-label', shown ? '隐藏密码' : '显示密码');
    event.currentTarget.setAttribute('aria-pressed', String(shown));
  });
  form.addEventListener('submit', async (event) => {
    event.preventDefault();
    if (pending) return;
    reset();
    const size = new TextEncoder().encode(password.value).length;
    if (size < 8 || size > 128 || password.value.includes('\0')) {
      error.textContent = errors['invalid-password'];
      error.hidden = false;
      return;
    }
    pending = true;
    username.disabled = password.disabled = submit.disabled = true;
    for (const tab of tabs) tab.disabled = true;
    submit.textContent = mode === 'register' ? '正在注册…' : '正在查询…';
    try {
      const response = await fetch(`/world/accounts/${mode}`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ username: username.value, password: password.value }),
        cache: 'no-store',
        credentials: 'omit',
      });
      const account = await response.json();
      if (!response.ok) throw new Error(errors[account.error] || '请求失败，请稍后重试。');
      if (!/^[0-9a-f]{64}$/.test(account.token)) throw new Error('账号服务返回了无效 Token。');
      const url = new URL('/', window.location.href);
      url.searchParams.set('token', account.token);
      document.getElementById('result-title').textContent =
        mode === 'register' ? '账号已创建' : '已找到账号';
      document.getElementById('result-name').textContent = account.username;
      document.getElementById('account-token').value = account.token;
      loginUrl.value = url.href;
      document.getElementById('enter-game').href = url.href;
      password.value = '';
      result.hidden = false;
      result.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
    } catch (failure) {
      error.textContent =
        failure instanceof TypeError ? '连接失败，请检查网络后重试。' : failure.message;
      error.hidden = false;
    } finally {
      pending = false;
      username.disabled = password.disabled = submit.disabled = false;
      for (const tab of tabs) tab.disabled = false;
      submit.textContent = mode === 'register' ? '注册账号' : '查询 Token';
    }
  });
  document.getElementById('copy-link').addEventListener('click', async () => {
    const status = document.getElementById('copy-status');
    try {
      if (!navigator.clipboard?.writeText) throw new Error('Clipboard unavailable');
      await navigator.clipboard.writeText(loginUrl.value);
      status.textContent = '登录链接已复制。';
    } catch {
      loginUrl.focus();
      loginUrl.select();
      status.textContent = '请复制已选中的登录链接。';
    }
  });
})();
