'use strict';

// These are demo workspaces. Permissions for real requests belong to the CGI.
const workspaces = {
  guest: {start: '#home', views: ['home','schedule']},
  customer: {start: '#home', views: ['home','schedule','orders','order','pay']},
  cashier: {start: '#home', views: ['home','schedule','orders','order','pay']},
  controller: {start: '#control', views: ['control']},
  admin: {start: '#admin', views: ['admin']},
};
let role = demoMode ? 'customer' : 'guest';
if (demoMode) {
  try {
    const saved = sessionStorage.getItem('cinema.role');
    if (Object.hasOwn(workspaces, saved)) role = saved;
  } catch { /* Local files may lack session storage. */ }
}

function canView(view) {
  return workspaces[role].views.includes(view);
}

function visibleOrders() {
  if (role === 'cashier') return db.orders;
  return role === 'customer' ? db.orders.filter(order => order.channel !== 'cashier') : [];
}

function cashierLookup() {
  const form = element('form', 'lookup');
  const label = element('label', '', demoMode ? 'Номер заказа или код билета' : 'UUID заказа');
  const input = element('input');
  input.required = true;
  input.type = 'search';
  input.autocomplete = 'off';
  input.maxLength = 256;
  input.placeholder = demoMode ? 'D101 или D101-4' : 'Номер из заказа';
  input.name = 'lookup';
  label.append(input);
  const error = element('p', 'warning');
  error.role = 'status';
  input.oninput = () => { error.textContent = ''; };
  form.append(label, element('button', 'primary', 'Найти'), error);
  form.onsubmit = event => {
    event.preventDefault();
    const code = input.value.trim().replace(/^№\s*/, '').toUpperCase();
    if (!demoMode) {
      if (!validOrderId(code)) error.textContent = 'Укажите UUID заказа.';
      else {
        refreshOrderId = code.toLowerCase();
        location.hash = '#order/' + refreshOrderId;
      }
      return;
    }
    const order = db.orders.find(o => o.id.toUpperCase() === code ||
      o.tickets.some(t => t.code.toUpperCase() === code));
    if (order) location.hash = orderUrl(order);
    else error.textContent = 'Заказ не найден. Проверьте номер или код билета.';
  };
  return form;
}

function renderWorkspace() {
  const cashier = role === 'cashier';
  document.body.dataset.role = role;
  byId('customer-field').hidden = !cashier;
  byId('customer-id').value = cashier && demoMode ? '2' : '';
  if (!demoMode) renderAccount();
  byId('role').value = role;
  document.querySelector('.brand').href = workspaceStart();
  document.querySelector('.hero').hidden = cashier;
  document.querySelector('.cashier-head').hidden = !cashier;
  byId('lookup').replaceChildren();
  if (cashier) byId('lookup').append(cashierLookup());
  byId('sales-link').textContent = cashier ? 'Новая продажа' : 'Афиша';
  byId('sales-link').href = cashier ? '#home' : '#schedule';
  byId('orders-link').textContent = cashier ? 'Все заказы' : 'Мои заказы';
  byId('schedule-title').textContent = cashier ? 'Выбор сеанса' : 'Афиша и сеансы';
  byId('order-title').textContent = cashier ? 'Заказ зрителя' : 'Выбранные места';
  for (const a of document.querySelectorAll('nav a')) {
    a.hidden = !canView(a.hash.slice(1).split('/')[0]) || (!demoMode && a.hash === '#admin');
  }
}

function switchWorkspace() {
  if (!demoMode || pending || busyOrders.size) {
    byId('role').value = role;
    return;
  }
  role = byId('role').value;
  try { sessionStorage.setItem('cinema.role', role); } catch { /* Use the current tab only. */ }
  clearSelection();
  renderWorkspace();
  history.replaceState(null, '', workspaces[role].start);
  route();
  renderSchedule();
}

function workspaceStart() {
  return !demoMode && role === 'admin' ? '#admin/reports' : workspaces[role].start;
}
