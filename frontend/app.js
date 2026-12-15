'use strict';

const page = byId('page');
const storageKey = 'cinema.demo.v1';
function readState() {
  if (!demoMode) return {orders:[]};
  try {
    const saved = localStorage.getItem(storageKey);
    if (saved) return JSON.parse(saved);
  } catch { /* Storage may be disabled for local files. */ }
  return createDemo();
}
let db = readState();

function saveState() {
  if (!demoMode) return;
  try {
    localStorage.setItem(storageKey, JSON.stringify(db));
  } catch {
    byId('mode').textContent = (demoMode ? 'Демо' : 'CGI') + ' · без сохранения';
  }
}

function button(text, onClick, style = '') {
  const node = element('button', style, text);
  node.type = 'button';
  node.onclick = onClick;
  return node;
}
function link(text, href, style = '') {
  const node = element('a', style, text);
  node.href = href;
  return node;
}
function heading(title, hint) {
  const group = element('div', 'heading');
  group.append(element('h1', '', title));
  if (hint) group.append(element('p', 'muted', hint));
  page.append(group);
}
function panel(title, hint) {
  const box = element('article', 'panel');
  box.append(element('h2', '', title));
  if (hint) box.append(element('p', 'muted', hint));
  return box;
}
function confirmAction(title, text, label) {
  const modal = byId('confirm');
  modal.returnValue = 'no';
  byId('question').textContent = title;
  byId('details').textContent = text;
  byId('agree').textContent = label;
  modal.showModal();
  return new Promise(resolve => {
    modal.querySelector('form').onsubmit = event => {
      event.preventDefault();
      modal.close();
      resolve(event.submitter?.value === 'yes');
    };
    modal.oncancel = () => resolve(false);
  });
}

function clearSelection() {
  ++hallRequest;
  session = null;
  hall = null;
  selections.clear();
  notice = '';
  byId('session-label').textContent = 'Выберите сеанс в расписании.';
  renderHall();
  renderOrder();
}

byId('book').onclick = async () => {
  const places = selectedPlaces();
  if (pending || !places.length || !session) return;
  if (role === 'guest') return openLogin();
  if (!['customer','cashier'].includes(role)) return;
  if (places.length > maxSeats) { notice = limitNotice; renderOrder(); return; }
  if (role === 'cashier' && (!selectedCustomer ||
      buyerEmail.value.trim().toLowerCase() !== selectedCustomer.email.toLowerCase())) {
    buyerEmail.oninput();
    buyerEmail.focus();
    return;
  }
  const sentAt = Date.now();
  if (Date.parse(session.starts_at) <= sentAt) {
    notice = 'Сеанс уже начался. Выберите другой.';
    renderSchedule();
    renderOrder();
    return;
  }
  const identity = identityVersion;
  pending = true;
  buyerEmail.disabled = findBuyer.disabled = true;
  byId('role').disabled = true;
  notice = '';
  renderSchedule();
  renderHall();
  renderOrder();
  let created;
  try {
    const fields = {session_id: session.id, seat_ids: places.map(place => place.id).join(',')};
    if (role === 'cashier') fields.customer_id = selectedCustomer.id;
    const data = await requestApi('reserve', fields, 'POST');
    if (identity !== identityVersion) return;
    created = readReservation(data, session, places);
    created.channel = role;
    if (role === 'cashier') created.customerId = fields.customer_id;
    ++historyVersion;
    db.orders = [created, ...db.orders.filter(item => item.id !== created.id)];
    saveState();
    clearSelection();
  } catch (error) {
    if (error.status === 409 && (!error.code || error.code === 'SEAT_UNAVAILABLE')) notice = 'Часть мест уже недоступна. Проверьте выбор на обновлённой схеме.';
    else if (error.status === 404 && !error.code) {
      notice = 'Стенд пока не поддерживает бронирование. В демоверсии можно проверить весь заказ.';
    } else if (error.code === 'MAINTENANCE_MODE') notice = error.message;
    else if (error.status >= 400 && error.status < 500) notice = 'Не удалось создать заказ. ' + error.message;
    else {
      notice = 'Статус заказа неизвестен. Уточните его на стенде перед повторным бронированием.';
      selections.clear();
    }
    if (session) await loadHall(session);
  } finally {
    pending = false;
    buyerEmail.disabled = findBuyer.disabled = false;
    byId('role').disabled = false;
    renderSchedule();
    renderHall();
    renderOrder();
  }
  if (created) {
    if (role === 'cashier') resetBuyer();
    location.hash = orderUrl(created);
  }
};

function route() {
  let [view, key] = location.hash.slice(1).split('/');
  if (!canView(view || 'home')) {
    history.replaceState(null, '', workspaceStart());
    [view, key] = location.hash.slice(1).split('/');
  }
  const home = !view || view === 'home' || view === 'schedule';
  const returning = byId('catalog').hidden;
  page.hidden = home;
  byId('catalog').hidden = !home;
  page.replaceChildren();
  byId('counter').textContent = visibleOrders().filter(o => !o.unapplied && o.status === 'reserved').length || '';
  for (const a of document.querySelectorAll('nav a')) {
    const active = home ? byId('sales-link').hash : ['pay','order'].includes(view) ? '#orders'
      : view === 'admin' && key === 'reports' ? '#admin/reports' : '#' + view;
    if (a.hash === active) a.setAttribute('aria-current', 'page');
    else a.removeAttribute('aria-current');
  }
  if (home) {
    if (returning && !pending) {
      clearSelection();
      byId('films').replaceChildren();
      byId('dates').replaceChildren();
      loadSchedule();
    }
    if (view === 'schedule') byId('schedule').scrollIntoView();
    else window.scrollTo(0,0);
    return;
  }
  if (view === 'control') controllerPage();
  else if (view === 'admin') adminPage(key);
  else if (view === 'orders') demoMode ? orderList() : loadHistory(true);
  else {
    const order = visibleOrders().find(o => encodeURIComponent(o.id) === key);
    if (!demoMode && (!order || key === refreshOrderId) && validOrderId(key)) retrieveOrder(key);
    else orderPage(order, view === 'pay');
  }
  page.focus({preventScroll: true});
  window.scrollTo(0,0);
}

function tick() {
  let changed = false;
  for (const order of db.orders) {
    if (!busyOrders.has(order.id) && order.status === 'reserved' && order.expires <= Date.now()) {
      order.status = 'expired';
      changed = true;
    }
  }
  for (const clock of document.querySelectorAll('[data-expires]')) {
    clock.textContent = countdown(Number(clock.dataset.expires));
  }
  if (session && !pending && Date.parse(session.starts_at) <= Date.now() && !byId('book').disabled) {
    notice = 'Сеанс уже начался. Выберите другой.';
    renderSchedule();
    renderOrder();
  }
  if (!changed) return;
  saveState();
  byId('counter').textContent = visibleOrders().filter(o => !o.unapplied && o.status === 'reserved').length || '';
  if (location.hash.startsWith('#ord') || location.hash.startsWith('#pay')) route();
  if (!byId('catalog').hidden && !pending) {
    loadSchedule();
    if (session) loadHall(session);
  }
}

document.body.dataset.demoMode = String(demoMode);
byId('mode').textContent = demoMode ? 'Демо · без списаний' : 'Стенд CGI';
for (const node of document.querySelectorAll('[data-demo]')) node.hidden = !demoMode;
if (location.protocol === 'file:') byId('switch-mode').hidden = true;
else if (demoMode) {
  byId('switch-mode').href = location.pathname;
  byId('switch-mode').textContent = 'Перейти на стенд CGI';
}
byId('reset-demo').onclick = async () => {
  if (!demoMode || !await confirmAction('Сбросить демоданные?',
    'Локальные тестовые заказы и изменения каталога будут удалены. Расписание начнётся с завтрашнего дня.', 'Сбросить')) return;
  db = createDemo();
  saveState();
  location.replace(location.href.split('#')[0] + '#home');
  location.reload();
};
byId('role').onchange = switchWorkspace;
byId('reload-schedule').onclick = loadSchedule;

window.addEventListener('storage', event => {
  if (event.key !== storageKey || !demoMode || pending || busyOrders.size) return;
  db = readState();
  route();
  if (!byId('catalog').hidden) {
    loadSchedule();
    if (session) loadHall(session);
  }
});
async function start() {
  if (!demoMode) {
    byId('catalog').hidden = true;
    document.querySelector('nav').hidden = true;
  }
  await prepareAccount();
  document.querySelector('nav').hidden = false;
  byId('catalog').hidden = false;
  renderWorkspace();
  window.addEventListener('hashchange', route);
  saveState();
  tick();
  route();
  if (!byId('catalog').hidden) loadSchedule();
  setInterval(tick, 1000);
  document.addEventListener('visibilitychange', tick);
}
start();
