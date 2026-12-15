'use strict';

const labels = {
  reserved: 'В резерве', paid: 'Оплачен', expired: 'Резерв истёк',
  cancelled: 'Заказ отменён', partially_refunded: 'Частичный возврат', refunded: 'Возврат выполнен',
};
const seatLabel = place => 'Ряд ' + place.row + ', место ' + place.number + (place.vip ? ' · VIP' : '');
const rubles = cents => cents == null ? 'Уточняется' : money.format(cents / 100);
const orderUrl = order => '#order/' + encodeURIComponent(order.id);

function countdown(expires) {
  const seconds = Math.max(0, Math.ceil((expires - Date.now()) / 1000));
  return [Math.floor(seconds / 60), seconds % 60].map(n => String(n).padStart(2, '0')).join(':');
}

function orderBadge(order) {
  if (order.compensated) return element('span', 'badge paid', 'Компенсация выполнена');
  if (order.unapplied) return element('span', 'badge compensation', 'Нужна компенсация');
  const status = element('span', 'badge ' + order.status, labels[order.status]);
  if (order.status === 'reserved') {
    const clock = element('time', '', countdown(order.expires));
    clock.dataset.expires = order.expires;
    status.append('  ', clock);
  }
  return status;
}

function orderList(warning = '') {
  const cashier = role === 'cashier';
  const list = visibleOrders();
  heading(cashier ? 'Все заказы' : 'Мои заказы', demoMode ? 'Тестовые заказы в этом браузере' : 'Выберите заказ, чтобы проверить статус и открыть билеты.');
  if (warning) page.append(element('p','warning',warning));
  if (!demoMode) page.append(button('Обновить историю', () => loadHistory(true)));
  if (cashier || !demoMode) page.append(cashierLookup());
  if (cashier) page.append(link('Новая продажа', '#home', 'action'));
  if (!list.length && !warning) {
    page.append(panel('Заказов пока нет', 'Выберите фильм, сеанс и места в зале.'), link('К афише', '#schedule', 'action'));
  }
  for (const order of list) {
    const card = link('', orderUrl(order), 'panel split order-link');
    if (!demoMode) card.onclick = event => {
      if (!event.ctrlKey && !event.metaKey && !event.shiftKey) refreshOrderId = order.id;
    };
    const info = element('div');
    info.append(element('p', 'muted', '№ ' + order.id), element('h2', '', order.show.film.title),
      element('p', 'muted', sessionDetails(order.show)));
    if (cashier && order.channel) info.append(element('small', 'muted', order.channel === 'cashier' ? 'Касса' : 'Онлайн'));
    card.append(info, orderBadge(order), element('strong', '', rubles(order.total) + '  ›'));
    page.append(card);
  }
}

function sessionDetails(show) {
  return dateAndTime.format(new Date(show.starts_at)) + ' МСК · ' + show.hall.name;
}

function orderPage(order, payment = false) {
  if (!order) return orderList();
  const back = element('div', 'split');
  back.append(link(role === 'cashier' ? '← Все заказы' : '← Мои заказы', '#orders', 'muted'));
  if (role === 'cashier') back.append(link('Новая продажа', '#home', 'tab-link'));
  page.append(back);
  heading(payment && order.status === 'reserved' ? 'Оплата заказа' : 'Заказ № ' + order.id);
  const grid = element('div', 'columns');
  const summary = panel(order.show.film.title, sessionDetails(order.show));
  const controls = element('aside', 'panel stack');
  if (role === 'cashier' && order.customerId) summary.append(element('p','muted','ID зрителя ' + order.customerId));
  grid.append(summary, controls);
  page.append(grid);
  for (const place of order.places) summary.append(element('p', 'seat-line', seatLabel(place) + ' · ' + rubles(place.price)));
  const total = element('div', 'total');
  total.append('Итого', element('strong', '', rubles(order.total)));
  summary.append(total);
  controls.append(orderBadge(order));


  if (order.error) controls.append(element('p', 'warning', order.error));
  if (busyOrders.has(order.id)) {
    controls.append(element('p', 'muted', 'Ожидаем ответ…'));
    return;
  }
  if (!demoMode) back.append(button('Обновить статус', () => retrieveOrder(order.id)));
  if (order.compensated) {
    controls.append(element('p','success','Списание компенсировано. Билеты по этой оплате не выпускались.'));
    return;
  }
  if (order.unapplied) {
    const warning = element('p', 'warning', 'Деньги списаны, но оплата не применена к заказу. Билеты не выпущены. Требуется компенсация. Не платите повторно. Обратитесь в кассу с номером заказа.');
    warning.role = 'alert';
    controls.append(warning);
    if (order.compensationKey) controls.append(element('p','key-note','Номер попытки оплаты'),
      element('code','attempt-key',order.compensationKey));
    if (role === 'cashier') compensationForm(order, controls);
    return;
  }
  if (role === 'cashier' && !demoMode && !order.tickets.length) compensationForm(order, controls);
  if (order.status === 'reserved') {
    controls.append(element('p', 'muted', 'Оплатите до ' + timeOnly.format(new Date(order.expires)) + ' МСК.'));
    if (payment) {
      if (order.declined) {
        const warning = element('p', 'warning', 'Оплата отклонена. Места остаются в резерве. Повторите попытку до окончания таймера.');
        warning.role = 'alert';
        controls.append(warning);
      }
      controls.append(element('h3', '', demoMode ? 'Тестовая оплата' : 'Подтверждение оплаты'),
        element('p', 'muted', demoMode ? 'Списания не будет. Данные карты не требуются.' : 'Учебная оплата. Реальные деньги не списываются.'));
      if (Date.parse(order.show.starts_at) > Date.now()) {
        controls.append(button(order.attempt ? 'Повторить запрос оплаты' : 'Оплатить ' + rubles(order.total),
          () => updateOrder(order, 'pay'), 'primary'));
        if (demoMode) {
          for (const [status,title] of [['failed','Проверить отказ банка'],['unapplied','Списание без выдачи билета']]) {
            controls.append(button(title, () => {
              if (order.expires <= Date.now()) return tick();
              nextDemoPayment = status;
              updateOrder(order, 'pay');
            }));
          }
        }
      } else controls.append(element('p', 'warning', 'Сеанс уже начался.'));
      controls.append(link('Вернуться к заказу', orderUrl(order), 'muted'));
    } else {
      controls.append(link('Перейти к оплате', '#pay/' + encodeURIComponent(order.id), 'action'),
        button('Отменить заказ', async () => {
          if (await confirmAction('Отменить заказ?', 'Все выбранные места снова станут доступны.', 'Отменить заказ')) {
            updateOrder(order, 'cancel');
          }
        }));
    }
    return;
  }
  if (['paid','partially_refunded','refunded'].includes(order.status)) {
    const returned = order.tickets.filter(t => t.status === 'cancelled');
    if (order.status !== 'refunded') {
      controls.append(element('h3', 'success', 'Оплата прошла успешно'),
        element('p', 'muted', 'Покажите контролёру код каждого действующего билета при входе.'));
    }
    if (returned.length) controls.append(element('p', '', 'Возвращено ' +
      rubles(returned.reduce((sum,t) => sum + t.place.price, 0))));
    if (order.tickets.some(t => t.status === 'issued' && !t.refundPending)) {
      controls.append(button('Печать билетов', () => window.print()));
    }
    const tickets = element('div', 'tickets');
    page.append(element('h2', '', 'Электронные билеты'), tickets);
    for (const ticket of order.tickets) {
      const stub = panel(order.show.film.title, sessionDetails(order.show));
      stub.classList.add('ticket');
      stub.append(element('h3', '', seatLabel(ticket.place)), element('p', 'muted', rubles(ticket.place.price)));
      if (ticket.refundPending) {
        stub.classList.add('inactive');
        stub.append(element('p', 'warning', messages.REFUND_PENDING));
      } else if (ticket.status === 'issued') {
        appendTicketCode(stub, ticket);
        if (Date.parse(order.show.starts_at) > Date.now()) {
          stub.append(button('Вернуть билет', async () => {
            if (await confirmAction('Вернуть билет?', seatLabel(ticket.place) + ' · ' + rubles(ticket.place.price) +
              '. Билет будет аннулирован.', 'Оформить возврат')) updateOrder(order, 'refund', ticket);
          }));
        }
      } else {
        stub.classList.add('inactive');
        stub.append(element('p', 'muted', ticket.status === 'used' ? 'Проход выполнен' : 'Билет возвращён'));
      }
      tickets.append(stub);
    }
  } else {
    controls.append(element('p', 'muted', 'Выберите новый сеанс в афише.'), link('К афише', '#schedule', 'action'));
  }
}

const busyOrders = new Set();

async function updateOrder(order, action, ticket) {
  const compensation = action === 'compensate_payment';
  if (busyOrders.has(order.id) || (compensation ? role !== 'cashier' : order.unapplied)) return;
  if (!compensation && order.status === 'reserved' && order.expires <= Date.now()) return tick();
  const retry = action === 'pay' && Boolean(order.attempt);
  const identity = identityVersion;
  ++historyVersion;
  const originalHash = location.hash;
  busyOrders.add(order.id);
  byId('role').disabled = true;
  delete order.error;
  const fields = ticket ? {ticket_id: ticket.code} : {order_id: order.id};
  if (compensation) fields.attempt_id = order.compensationKey;
  if (action === 'pay') {
    order.declined = false;
    order.attempt ??= attemptId();
    fields.attempt_id = order.attempt;
    paymentAttempt(order,order.attempt);
    saveState();
  }
  route();
  try {
    const data = await requestApi(action, fields, 'POST');
    if (identityVersion !== identity) return;
    if (action === 'pay') {
      if (!demoMode && (retry || ['refunded','partially_refunded'].includes(data?.order_status) ||
          data?.tickets?.some(t => t.status !== 'issued' || t.refund_pending))) {
        requireResult(data?.order_id === order.id && ['succeeded','failed','unapplied'].includes(data.payment?.status));
        if (data.payment.status === 'unapplied') {
          applyPayment(order, data);
          paymentAttempt(order, 'unapplied:' + order.compensationKey);
        }
        const snapshot = await requestApi('order', {order_id:order.id});
        if (identityVersion !== identity) return;
        const fresh = await orderSnapshot(order.id, snapshot);
        if (identityVersion !== identity) return;
        if (data.payment.status === 'succeeded') requireResult(['paid','partially_refunded','refunded'].includes(fresh.status));
        if (data.payment.status === 'failed' && fresh.status === 'reserved') fresh.declined = true;
        Object.assign(order, fresh);
        delete order.attempt;
      } else applyPayment(order, data);
      paymentAttempt(order, order.unapplied ? (order.compensated ? 'compensated:' : 'unapplied:') + order.compensationKey : null);
    }
    if (compensation) {
      requireResult(data?.status === 'succeeded' && data.order_id === order.id &&
        data.ticket_id === null && data.amount === order.total);
      order.compensated = order.unapplied = true;
      paymentAttempt(order, 'compensated:' + order.compensationKey);
    }
    if (action === 'cancel') {
      requireResult(data?.id === order.id && data.status === 'cancelled');
      order.status = 'cancelled';
    }
    if (action === 'refund') {
      requireResult(data?.status === 'succeeded' && data.ticket_id === ticket.code && data.order_id === order.id && data.amount === ticket.place.price &&
        data.ticket_status === 'cancelled' && ['paid','partially_refunded','refunded'].includes(data.order_status));
      ticket.status = 'cancelled';
      ticket.refundedAt = data.refunded_at ?? new Date().toISOString();
      order.status = data.order_status === 'paid' ? 'partially_refunded' : data.order_status;
    }
  } catch (e) {
    if (compensation && !order.unapplied) delete order.compensationKey;
    if (e.code === 'RESERVATION_EXPIRED') order.status = 'expired';
    if (e.code === 'ORDER_CANCELLED') order.status = 'cancelled';
    if (identityVersion !== identity) return;
    if (ticket && e.code === 'REFUND_PENDING') ticket.refundPending = true;
    if (ticket && e.code === 'TICKET_CANCELLED') ticket.status = 'cancelled';
    if (ticket && e.code === 'TICKET_ALREADY_USED') ticket.status = 'used';
    order.error = e.status ? e.message : 'Результат не подтверждён. Уточните статус в кассе.';
  } finally {
    busyOrders.delete(order.id);
    byId('role').disabled = busyOrders.size > 0;
    saveState();
    if (!demoMode && identity === identityVersion && location.hash === '#orders') loadHistory(true);
    if (identity === identityVersion && location.hash !== originalHash &&
        [orderUrl(order), '#pay/' + encodeURIComponent(order.id)].includes(location.hash)) route();
    if (identity === identityVersion && location.hash === originalHash) {
      if (action === 'pay' && (order.status !== 'reserved' || order.unapplied) && originalHash !== orderUrl(order)) location.hash = orderUrl(order);
      else route();
    }
  }
}

function controllerPage() {
  heading('Проверка билетов', 'Введите код с электронного билета. Успешная проверка сразу регистрирует проход.');
  const form = element('form', 'panel stack narrow');
  const showLabel = element('label', '', 'Сеанс');
  const select = element('select');
  select.name = 'session_id';
  select.required = true;
  select.add(new Option('Загружаем сеансы…', ''));
  showLabel.append(select);
  const label = element('label', '', 'Код билета');
  const input = element('input');
  input.required = true;
  input.autocomplete = 'off';
  input.placeholder = demoMode ? 'Например, D101-4' : 'Код с билета';
  input.maxLength = 256;
  label.append(input);
  const result = element('div');
  result.role = 'status';
  const submit = element('button', 'primary', 'Проверить и погасить');
  const upload = uploadTicket(input, submit, result);
  upload.querySelector('input').disabled = true;
  form.append(showLabel, label, upload, submit, result);
  select.disabled = submit.disabled = true;
  requestApi('sessions').then(data => {
    const shows = asList(data).sort((a,b) => Date.parse(a.starts_at) - Date.parse(b.starts_at));
    select.replaceChildren(new Option(shows.length ? 'Выберите сеанс' : 'Сеансов нет', ''));
    for (const s of shows) {
      const film = s.film_title ?? (demoMode && db.films.find(f => f.id === s.film_id)?.title);
      select.add(new Option([dateAndTime.format(new Date(s.starts_at)), s.hall_name, film].join(' · '),s.id));
    }
    upload.querySelector('input').disabled = select.disabled = submit.disabled = !shows.length;
  }).catch(() => {
    select.replaceChildren(new Option('Сеансы недоступны',''));
    result.replaceChildren(button('Повторить загрузку', route));
  });
  select.onchange = () => result.replaceChildren();
  page.append(form);

  form.onsubmit = async event => {
    event.preventDefault();
    if (submit.disabled || !select.value || !input.value.trim()) return;
    const raw = input.value.trim();
    const code = demoMode ? raw.toUpperCase() : validOrderId(raw) ? raw.toLowerCase() : raw;
    select.disabled = upload.querySelector('input').disabled = input.disabled = submit.disabled = true;
    result.className = '';
    result.textContent = 'Проверяем билет…';
    try {
      const data = await requestApi('validate_ticket', {ticket_id: code, session_id:select.value}, 'POST');
      requireResult(data?.id === code && data.status === 'used' && data.session_id === Number(select.value));
      if (!demoMode) requireResult(data.film_title && data.hall_name && data.row_number > 0 && data.seat_number > 0);
      const order = db.orders.find(o => o.id === data.order_id);
      const ticket = order?.tickets.find(t => t.code === code);
      if (ticket) {
        ticket.status = 'used';
        ticket.usedAt = data.used_at ?? new Date().toISOString();
        saveState();
      }
      const info = ticket ? sessionText(order.show) + ' · ' + seatLabel(ticket.place)
        : [data.film_title, data.hall_name, seatLabel({row:data.row_number,number:data.seat_number})].join(' · ');
      result.className = 'admission accepted';
      result.replaceChildren(element('h2', 'success', 'Проход разрешён'), element('p', 'muted', info));
    } catch (e) {
      result.className = 'admission denied';
      result.replaceChildren(element('h2', 'warning', 'Проход не подтверждён'),
        element('p', '', e.status ? e.message : 'Нет подтверждения от сервера.'));
    } finally {
      select.disabled = upload.querySelector('input').disabled = input.disabled = submit.disabled = false;
      input.select();
    }
  };
  input.oninput = () => result.replaceChildren();
}

function compensationForm(order, controls) {
  const box = element('details','compensate-box');
  box.open = Boolean(order.unapplied);
  box.append(element('summary','','Компенсация списания без билета'));
  const form = element('form','stack');
  const label = element('label','','Исходный номер попытки оплаты');
  const input = element('input');
  input.required = true;
  input.name = 'attempt_id';
  input.placeholder = 'UUID попытки';
  input.value = order.compensationKey || '';
  input.readOnly = Boolean(order.compensationKey);
  const error = element('p','warning');
  error.role = 'alert';
  label.append(input);
  const submit = element('button','','Компенсировать списание');
  form.append(label, error, submit);
  form.onsubmit = async event => {
    event.preventDefault();
    const key = input.value.trim().toLowerCase();
    if (!validOrderId(key)) { error.textContent = 'Проверьте UUID попытки оплаты.'; return; }
    if (role !== 'cashier' || busyOrders.has(order.id) ||
        !await confirmAction('Компенсировать списание?', 'Заказ № ' + order.id + ' · ' + rubles(order.total), 'Подтвердить') ||
        !form.isConnected) return;
    order.compensationKey = key;
    updateOrder(order, 'compensate_payment');
  };
  box.append(form);
  controls.append(box);
}
