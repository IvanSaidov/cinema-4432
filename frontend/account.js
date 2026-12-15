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
  ++historyVersion;
  refreshOrderId = undefined;
  account = user;
  role = user?.role ?? 'guest';
  db = {orders:[]};
  if (!preserve) clearSelection();
  renderWorkspace();
  if (account && canView('orders') && location.hash !== '#orders') loadHistory();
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
  updatePasswordHint();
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

// The CGI counts UTF-8 bytes. A Cyrillic letter takes two bytes.
function updatePasswordHint() {
  const field = byId('account-password');
  const hint = byId('password-hint');
  hint.hidden = !registration;
  field.removeAttribute('aria-invalid');
  if (!registration || !field.value) {
    hint.className = 'muted';
    hint.textContent = registration ? 'Для пароля из латинских букв и цифр нужно минимум 8 символов.' : '';
    return !registration;
  }
  const size = new TextEncoder().encode(field.value).length;
  if (size >= 8 && size <= 1024) {
    hint.className = 'success';
    hint.textContent = 'Длина пароля подходит.';
    return true;
  }
  field.setAttribute('aria-invalid', 'true');
  hint.className = 'warning';
  if (size > 1024) {
    hint.textContent = 'Пароль слишком длинный. Сократите его до 1024 байт.';
  } else {
    const left = 8 - size;
    const unit = left === 1 ? 'символ' : left < 5 ? 'символа' : 'символов';
    const letters = left === 1 ? 'латинскую букву' : left < 5 ? 'латинские буквы' : 'латинских букв';
    hint.textContent = 'Пароль слишком короткий. ' + (size === field.value.length
      ? `Добавьте ещё ${left} ${unit}.`
      : `Можно добавить ещё ${left} ${letters}.`);
  }
  return false;
}

function registrationError({name, email}) {
  const encoder = new TextEncoder();
  if (!name) return ['name', 'Введите имя.'];
  if (encoder.encode(name).length > 200) return ['name', 'Сократите имя до 200 байт (до 100 русских букв).'];
  if (encoder.encode(email).length > 254) return ['email', 'Сократите адрес электронной почты до 254 байт.'];
}

async function submitAccount(event) {
  event.preventDefault();
  const form = event.target;
  const action = registration ? 'register' : 'login';
  const fields = {email:form.elements.email.value.trim(), password:form.elements.password.value};
  if (registration) {
    fields.name = form.elements.namedItem('name').value.trim();
    const validPassword = updatePasswordHint();
    const problem = registrationError(fields);
    if (problem) {
      byId('auth-error').textContent = problem[1];
      form.elements.namedItem(problem[0]).focus();
      return;
    }
    if (!validPassword) {
      byId('auth-error').textContent = '';
      form.elements.password.focus();
      return;
    }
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
    let message = error.status ? error.message : 'Не удалось подтвердить вход или регистрацию.';
    if (error.status === 401) message = 'Проверьте почту и пароль.';
    if (action === 'register') {
      if (error.status === 404 || error.code === 'UNKNOWN_ACTION') {
        message = 'Регистрация пока недоступна на сервере. Обратитесь к администратору стенда.';
      } else if (error.code === 'REGISTRATION_CONFLICT') {
        message = messages.EMAIL_ALREADY_EXISTS;
      } else if (error.code === 'INVALID_PARAMETER') {
        message = 'Сервер отклонил данные регистрации. Проверьте имя и почту. Если ошибка повторится, сообщите администратору код INVALID_PARAMETER.';
      }
    }
    byId('auth-error').textContent = message;
  } finally {
    form.elements.password.value = '';
    updatePasswordHint();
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
  byId('account-password').oninput = () => {
    if (!registration) return;
    byId('auth-error').textContent = '';
    updatePasswordHint();
  };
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
