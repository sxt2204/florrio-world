(() => {
  'use strict';
  const form = document.getElementById('account-form');
  const username = document.getElementById('username');
  const nameField = document.getElementById('name-field');
  const tokenField = document.getElementById('token-field');
  const token = document.getElementById('login-token');
  const useLocal = document.getElementById('use-local-token');
  const password = document.getElementById('password');
  const submit = document.getElementById('submit');
  const error = document.getElementById('form-error');
  const result = document.getElementById('result');
  const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
  const loginUrl = document.getElementById('login-url');
  let mode = 'register';
  let pending = false;
  const actions = {
    register: { submit: '注册账号', pending: '正在注册…', title: '账号已创建' },
    token: { submit: '查询 Token', pending: '正在查询…', title: '已找到账号' },
    'reset-password': { submit: '重设密码', pending: '正在保存…', title: '密码已设置' },
  };

  const errors = {
    'invalid-name': '用户名不符合命名规则。',
    'invalid-token': '登录 Token 无效，请检查后重试。',
    'name-required': '这个游客账号还没有用户名，请设置永久用户名后再次提交。',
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
  function localToken() {
    try {
      return localStorage.getItem('cp6_player_id') || '';
    } catch {
      return '';
    }
  }
  function setMode(next) {
    if (pending) return;
    if (mode === 'reset-password' || next === 'reset-password') username.value = '';
    mode = next;
    reset();
    for (const tab of tabs) {
      const selected = tab.dataset.mode === mode;
      tab.setAttribute('aria-selected', String(selected));
      tab.tabIndex = selected ? 0 : -1;
    }
    document.getElementById('account-panel').setAttribute('aria-labelledby', `${mode}-tab`);
    const resetting = mode === 'reset-password';
    tokenField.hidden = token.disabled = !resetting;
    nameField.hidden = username.disabled = resetting;
    token.value = '';
    useLocal.hidden = !resetting || !localToken();
    document.getElementById('password-label').textContent = resetting ? '新密码' : '密码';
    password.autocomplete = mode === 'token' ? 'current-password' : 'new-password';
    password.value = '';
    submit.textContent = actions[mode].submit;
  }
  for (const tab of tabs) {
    tab.addEventListener('click', () => setMode(tab.dataset.mode));
    tab.addEventListener('keydown', (event) => {
      if (!['ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key) || pending) return;
      event.preventDefault();
      const offset = event.key === 'ArrowRight' ? 1 : -1;
      let next = tabs[(tabs.indexOf(tab) + offset + tabs.length) % tabs.length];
      if (event.key === 'Home') next = tabs[0];
      if (event.key === 'End') next = tabs.at(-1);
      setMode(next.dataset.mode);
      next.focus();
    });
  }
  for (const input of [username, password]) input.addEventListener('input', reset);
  token.addEventListener('input', () => {
    reset();
    nameField.hidden = username.disabled = true;
    username.value = '';
  });
  useLocal.addEventListener('click', () => {
    token.value = localToken();
    token.dispatchEvent(new Event('input'));
    password.focus();
  });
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
    const body = { password: password.value };
    if (!nameField.hidden) body.username = username.value;
    if (!tokenField.hidden) body.token = token.value.trim();
    pending = true;
    for (const field of [token, useLocal, username, password, submit]) field.disabled = true;
    for (const tab of tabs) tab.disabled = true;
    submit.textContent = actions[mode].pending;
    try {
      const response = await fetch(`/world/accounts/${mode}`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(body),
        cache: 'no-store',
        credentials: 'omit',
      });
      const account = await response.json();
      if (account.error === 'name-required') nameField.hidden = false;
      if (!response.ok) throw new Error(errors[account.error] || '请求失败，请稍后重试。');
      if (!/^[0-9a-f]{64}$/.test(account.token)) throw new Error('账号服务返回了无效 Token。');
      const url = new URL('/', window.location.href);
      url.searchParams.set('token', account.token);
      document.getElementById('result-title').textContent = actions[mode].title;
      document.getElementById('result-name').textContent = account.username;
      document.getElementById('account-token').value = account.token;
      loginUrl.value = url.href;
      document.getElementById('enter-game').href = url.href;
      password.value = '';
      token.value = '';
      if (mode === 'reset-password') nameField.hidden = true;
      result.hidden = false;
      result.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
    } catch (failure) {
      error.textContent =
        failure instanceof TypeError ? '连接失败，请检查网络后重试。' : failure.message;
      error.hidden = false;
    } finally {
      pending = false;
      username.disabled = nameField.hidden;
      token.disabled = tokenField.hidden;
      useLocal.disabled = password.disabled = submit.disabled = false;
      for (const tab of tabs) tab.disabled = false;
      submit.textContent = actions[mode].submit;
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
