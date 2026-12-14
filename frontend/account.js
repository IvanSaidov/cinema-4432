'use strict';

const roleNames = {customer:'Зритель', cashier:'Кассир', controller:'Контролёр', admin:'Администратор'};
let account = null;
let identityVersion = 0;
let registration = false;

function renderAccount() {
  byId('account-button').hidden = false;
  byId('account-button').textContent = account ? 'Выйти' : 'Войти';
  byId('account-name').hidden = !account;
  byId('account-name').textContent = account ? account.name + ' · ' + roleNames[role] : '';
}

function changeIdentity(user) {
  const preserve = role === 'guest' && user?.role === 'customer' && session;
  identityVersion++;
  account = user;
  role = user?.role ?? 'guest';
  db = {orders:[]};
  if (!preserve) clearSelection();
  renderWorkspace();
  byId('account-status').textContent = '';
}

function expireAccount() {
  if (!account || demoMode) return;
  changeIdentity(null);
  byId('account-status').textContent = 'Сессия истекла. Войдите снова.';
  history.replaceState(null, '', '#home');
  route();
}

async function currentUser() {
  const data = await requestApi('me');
  const user = data?.user ?? data;
  requireResult(Number.isSafeInteger(user?.id) && user.id > 0 && typeof user.name === 'string'
    && Object.hasOwn(roleNames, user.role));
  return {id:user.id, name:user.name, role:user.role};
}

function configureForm(register) {
  registration = register;
  const form = byId('account-form');
  byId('account-title').textContent = register ? 'Регистрация' : 'Вход';
  byId('account-submit').textContent = register ? 'Зарегистрироваться' : 'Войти';
  byId('account-switch').textContent = register ? 'Уже есть аккаунт' : 'Создать аккаунт';
  byId('name-row').hidden = !register;
  form.elements.namedItem('name').required = register;
  form.elements.password.autocomplete = register ? 'new-password' : 'current-password';
  form.elements.password.value = '';
  byId('auth-error').textContent = '';
}

function openLogin() {
  if (demoMode || account) return;
  configureForm(false);
  byId('account').showModal();
  byId('account-form').elements.email.focus();
}

function authBusy(busy) {
  for (const field of byId('account-form').elements) field.disabled = busy;
  byId('account-button').disabled = busy;
}

async function submitAccount(event) {
  event.preventDefault();
  const form = event.target;
  const action = registration ? 'register' : 'login';
  const fields = {email:form.elements.email.value.trim(), password:form.elements.password.value};
  if (registration) fields.name = form.elements.namedItem('name').value.trim();
  if (registration && !fields.name) {
    byId('auth-error').textContent = 'Введите имя.';
    return;
  }
  authBusy(true);
  byId('auth-error').textContent = '';
  try {
    await requestApi(action, fields, 'POST');
    if (action === 'register') {
      configureForm(false);
      byId('auth-error').textContent = 'Аккаунт создан. Войдите с указанной почтой.';
      return;
    }
    const user = await currentUser();
    changeIdentity(user);
    byId('account').close();
    history.replaceState(null, '', workspaceStart());
    route();
    renderSchedule();
    if (role === 'customer' && session) {
      await loadHall(session);
      byId('booking').scrollIntoView();
    }
  } catch (error) {
    byId('auth-error').textContent = error.status === 401 ? 'Проверьте почту и пароль.'
      : error.status ? error.message : 'Не удалось подтвердить вход или регистрацию.';
  } finally {
    form.elements.password.value = '';
    authBusy(false);
  }
}

async function logout() {
  if (!account || pending || busyOrders.size) return;
  authBusy(true);
  try {
    await requestApi('logout', {}, 'POST');
  } catch (error) {
    if (error.status !== 401) {
      byId('account-status').textContent = 'Сервер не подтвердил выход. Повторите попытку.';
      return;
    }
  } finally {
    authBusy(false);
  }
  changeIdentity(null);
  history.replaceState(null, '', '#home');
  route();
  renderSchedule();
}

async function prepareAccount() {
  if (demoMode) return;
  byId('account-button').onclick = () => account ? logout() : openLogin();
  byId('account-form').onsubmit = submitAccount;
  byId('account-switch').onclick = () => configureForm(!registration);
  byId('account-close').onclick = () => byId('account').close();
  byId('account').oncancel = event => {
    if (byId('account-submit').disabled) event.preventDefault();
  };
  byId('account').onclose = () => byId('account-form').reset();
  try {
    changeIdentity(await currentUser());
  } catch (error) {
    if (error.status !== 401) byId('account-status').textContent = error.status === 404
      ? 'Вход пока не подключён на стенде. Доступен просмотр афиши и мест.'
      : 'Не удалось проверить сессию. Доступен гостевой режим.';
  }
}
