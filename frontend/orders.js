'use strict';

const labels = {
  reserved: 'В резерве', paid: 'Оплачен', expired: 'Резерв истёк',
  cancelled: 'Заказ отменён', partially_refunded: 'Частичный возврат', refunded: 'Возврат выполнен',
};
const seatLabel = place => 'Ряд ' + place.row + ', место ' + place.number;
const rubles = cents => cents == null ? 'Уточняется' : money.format(cents / 100);
const orderUrl = order => '#order/' + encodeURIComponent(order.id);

function countdown(expires) {
  const seconds = Math.max(0, Math.ceil((expires - Date.now()) / 1000));
  return [Math.floor(seconds / 60), seconds % 60].map(n => String(n).padStart(2, '0')).join(':');
}

function orderBadge(order) {
  if (order.unapplied) return element('span', 'badge compensation', 'Нужна компенсация');
  const status = element('span', 'badge ' + order.status, labels[order.status]);
  if (order.status === 'reserved') {
    const clock = element('time', '', countdown(order.expires));
    clock.dataset.expires = order.expires;
    status.append('  ', clock);
  }
  return status;
}

function orderList() {
  const cashier = role === 'cashier';
  const list = visibleOrders();
  heading(cashier ? 'Все заказы' : 'Мои заказы', demoMode ? 'Тестовые заказы в этом браузере' : 'Статус по последнему ответу CGI в этой вкладке.');
  if (cashier || !demoMode) page.append(cashierLookup());
  if (cashier) page.append(link('Новая продажа', '#home', 'action'));
  if (!list.length) {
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
  if (order.unapplied) {
    const warning = element('p', 'warning', 'Деньги списаны, но оплата не применена к заказу. Билеты не выпущены. Требуется компенсация. Не платите повторно. Обратитесь в кассу с номером заказа.');
    warning.role = 'alert';
    controls.append(warning);
    return;
  }
  if (order.status === 'reserved') {
    controls.append(element('p', 'muted', 'Оплатите до ' + timeOnly.format(new Date(order.expires)) + ' МСК.'));
    if (payment) {
      if (order.declined) {
        const warning = element('p', 'warning', 'Оплата отклонена. Места остаются в резерве. Повторите попытку до окончания таймера.');
        warning.role = 'alert';
        controls.append(warning);
      }
      controls.append(element('h3', '', demoMode ? 'Тестовая оплата' : 'Подтверждение оплаты'),
        element('p', 'muted', demoMode ? 'Списания не будет. Данные карты не требуются.' : 'Сумму заказа подтвердил сервер киноцентра.'));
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
    if (order.tickets.some(t => t.status === 'issued')) {
      controls.append(button('Печать билетов', () => window.print()));
    }
    const tickets = element('div', 'tickets');
    page.append(element('h2', '', 'Электронные билеты'), tickets);
    for (const ticket of order.tickets) {
      const stub = panel(order.show.film.title, sessionDetails(order.show));
      stub.classList.add('ticket');
      stub.append(element('h3', '', seatLabel(ticket.place)), element('p', 'muted', rubles(ticket.place.price)));
      if (ticket.status === 'issued') {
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
  if (order.unapplied || busyOrders.has(order.id)) return;
  if (order.status === 'reserved' && order.expires <= Date.now()) return tick();
  const originalHash = location.hash;
  busyOrders.add(order.id);
  byId('role').disabled = true;
  delete order.error;
  const fields = ticket ? {ticket_id: ticket.code} : {order_id: order.id};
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
    if (action === 'pay') {
      applyPayment(order, data);
      if (order.unapplied) paymentAttempt(order, 'unapplied');
      else if (!order.attempt) paymentAttempt(order,null);
    }
    if (action === 'cancel') {
      requireResult(data?.id === order.id && data.status === 'cancelled');
      order.status = 'cancelled';
    }
    if (action === 'refund') {
      requireResult(data?.ticket_id === ticket.code && data.order_id === order.id && data.amount === ticket.place.price &&
        data.ticket_status === 'cancelled' && ['paid','partially_refunded','refunded'].includes(data.order_status));
      ticket.status = 'cancelled';
      ticket.refundedAt = data.refunded_at ?? new Date().toISOString();
      order.status = data.order_status === 'paid' ? 'partially_refunded' : data.order_status;
    }
  } catch (e) {
    if (e.code === 'RESERVATION_EXPIRED') order.status = 'expired';
    if (e.code === 'ORDER_CANCELLED') order.status = 'cancelled';
    if (ticket && e.code === 'TICKET_ALREADY_USED') ticket.status = 'used';
    order.error = e.status ? e.message : 'Результат не подтверждён. Уточните статус в кассе.';
  } finally {
    busyOrders.delete(order.id);
    byId('role').disabled = busyOrders.size > 0;
    saveState();
    if (location.hash === originalHash) {
      if (action === 'pay' && (order.status === 'paid' || order.unapplied) && originalHash !== orderUrl(order)) location.hash = orderUrl(order);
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
    const code = demoMode ? input.value.trim().toUpperCase() : input.value.trim();
    select.disabled = upload.querySelector('input').disabled = input.disabled = submit.disabled = true;
    result.textContent = 'Проверяем билет…';
    try {
      const data = await requestApi('validate_ticket', {ticket_id: code, session_id:select.value}, 'POST');
      requireResult(data?.id === code && data.status === 'used' && data.session_id === Number(select.value));
      const order = db.orders.find(o => o.id === data.order_id);
      const ticket = order?.tickets.find(t => t.code === code);
      if (ticket) {
        ticket.status = 'used';
        ticket.usedAt = data.used_at ?? new Date().toISOString();
        saveState();
      }
      const info = ticket ? sessionText(order.show) + ' · ' + seatLabel(ticket.place)
        : 'Сеанс № ' + data.session_id + ' · ID места ' + data.seat_id;
      result.replaceChildren(element('h2', 'success', 'Проход разрешён'), element('p', 'muted', info));
    } catch (e) {
      result.replaceChildren(element('h2', 'warning', 'Проход не подтверждён'),
        element('p', '', e.status ? e.message : 'Нет подтверждения от сервера.'));
    } finally {
      select.disabled = upload.querySelector('input').disabled = input.disabled = submit.disabled = false;
      input.select();
    }
  };
  input.oninput = () => result.replaceChildren();
}
