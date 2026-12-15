'use strict';

const demoMode = location.protocol === 'file:' || new URLSearchParams(location.search).get('demo') === '1';
const maxSeats = 10;
const limitNotice = 'В одном заказе до 10 мест. Снимите одно из выделений или оформите второй заказ.';
const reserveMs = 15 * 60 * 1000;

async function requestApi(action, fields = {}, method = 'GET') {
  if (demoMode) return method === 'POST' && action !== 'reserve' ? demoCheckout(action, fields) : demoRequest(action, fields);
  const identity = identityVersion;
  const params = new URLSearchParams({action, ...fields});
  const options = {method, credentials: 'same-origin', headers: {Accept: 'application/json'}, signal: AbortSignal.timeout(10000), cache: 'no-store'};
  const endpoint = '/cgi-bin/cinema.cgi';
  if (method === 'POST') {
    options.headers['Content-Type'] = 'application/x-www-form-urlencoded;charset=UTF-8';
    options.body = params.toString().replaceAll('%2C', ',');
  }
  const response = await fetch(method === 'POST' ? endpoint : endpoint + '?' + params, options);
  const result = await response.json().catch(() => null);
  if (!response.ok || result?.success !== true) {
    const message = result?.error?.message || result?.error || 'Неожиданный ответ CGI.';
    const code = result?.code || (message === 'Unknown action' ? 'UNKNOWN_ACTION' : undefined);
    if (identity === identityVersion && (response.status === 401 || code === 'UNAUTHORIZED') && !['login','register','me','logout'].includes(action)) {
      expireAccount();
    }
    const detail = response.status === 400 && Object.hasOwn(parameterHints, message) ? parameterHints[message] : '';
    const hint = detail || messages[code] || ({
        413:'Слишком большой объём данных.', 414:'Слишком длинная строка запроса.',
        415:'Сервер не поддерживает формат запроса.', 503:'Сервис временно недоступен. Повторите позже.',
      })[response.status] || 'Сервер отклонил запрос.';
    throw Object.assign(new Error(hint), {status: response.status, code});
  }
  return result.data;
}


const parameterHints = {
  'Maximum 10 seats per order': limitNotice,
  'Invalid ticket': 'Проверьте код билета.',
  'Invalid parameter: seat_ids': 'Проверьте выбранные места.',
  'Invalid email': 'Проверьте адрес электронной почты.',
  'Invalid seat type': 'Выберите обычное или VIP-место.',
  'Invalid age rating': 'Выберите возрастное ограничение фильма.',
  'Invalid price': 'Укажите положительную цену с точностью до копеек.',
  'Invalid date': 'Проверьте даты отчёта.',
  'Timestamp with timezone required': 'Проверьте дату и время сеанса.',
};

const messages = {
  OBJECT_IN_USE:'Объект используется. Изменение или удаление нарушит историю сеансов и заказов.',
  OBJECT_NOT_FOUND:'Объект не найден. Обновите список.',
  CUSTOMER_NOT_FOUND:'Зритель не найден. Проверьте адрес почты.',
  SESSION_OVERLAP:'В этом зале уже есть сеанс на выбранное время.',
  DUPLICATE_OBJECT:'Такая запись уже существует.',
  INVALID_STATE:'Текущее состояние не позволяет выполнить операцию. Обновите данные.',
  REFUND_PENDING:'Возврат обрабатывается. Билет временно недоступен.',
  REFUND_FAILED:'Возврат не выполнен. Проверьте статус в кассе.',
  PAYMENT_NOT_FOUND:'Платёж не найден. Сверьте номера заказа и попытки оплаты.',
  UNKNOWN_ACTION:'Эта операция ещё не подключена к CGI.',
  METHOD_NOT_ALLOWED:'Сервер не поддерживает такой способ запроса.',
  MAINTENANCE_MODE:'Идёт профилактика. Изменения не подтверждены. Повторите после окончания работ.',
  INVALID_PARAMETER: 'Проверьте параметры запроса.', DUPLICATE_SEAT: 'Место выбрано дважды.',
  SESSION_NOT_FOUND: 'Сеанс не найден.', SESSION_ALREADY_STARTED: 'Сеанс уже начался.',
  SEAT_NOT_FOUND: 'Место не найдено.', SEAT_UNAVAILABLE: 'Место уже занято.',
  ORDER_NOT_FOUND: 'Заказ не найден.', ORDER_ALREADY_PAID: 'Заказ уже оплачен.',
  ORDER_CANCELLED: 'Заказ отменён.', RESERVATION_EXPIRED: 'Срок резерва истёк.',
  AMOUNT_MISMATCH: 'Сумма изменилась. Уточните стоимость в кассе.',
  PAYMENT_CONFLICT: 'Уточните статус предыдущей оплаты в кассе.',
  TICKET_SESSION_MISMATCH: 'Билет выдан на другой сеанс.',
  TICKET_NOT_FOUND: 'Билет не найден.', TICKET_ALREADY_USED: 'Билет уже использован.',
  TICKET_CANCELLED: 'Билет аннулирован.', UNAUTHORIZED: 'Войдите в систему.',
  INVALID_CREDENTIALS: 'Проверьте почту и пароль.', EMAIL_ALREADY_EXISTS: 'Эта почта уже зарегистрирована.',
  FORBIDDEN: 'Недостаточно прав для этой операции.', INTERNAL_ERROR: 'Ошибка сервера.',
};

function requireResult(condition) {
  if (!condition) throw new Error('Не удалось подтвердить результат операции.');
}

function readReservation(data, show, places) {
  const expires = Date.parse(data?.expires_at);
  requireResult(typeof data?.id === 'string' && data.id && data.session_id === show.id &&
    data.status === 'reserved' && Number.isFinite(expires) &&
    Number.isSafeInteger(data.total_amount) && Array.isArray(data.items) && data.items.length === places.length);
  const items = places.map(place => {
    const item = data.items.find(i => String(i.seat_id) === place.id);
    requireResult(Number.isSafeInteger(item?.price) && item.price >= 0);
    return {...place, price: item.price};
  });
  requireResult(items.reduce((sum, item) => sum + item.price, 0) === data.total_amount);
  return {id: data.id, show, places: items, expires, status: 'reserved', tickets: [], total: data.total_amount};
}

function applyPayment(order, data) {
  requireResult(data?.order_id === order.id && data.payment);
  if (data.payment.status === 'unapplied') {
    requireResult(data.payment.amount === order.total && Array.isArray(data.tickets) && !data.tickets.length);
    order.compensationKey = order.attempt;
    order.compensated = data.payment.compensation_status === 'succeeded';
    order.unapplied = true;
    order.tickets = [];
    if (['reserved','expired','cancelled'].includes(data.order_status)) order.status = data.order_status;
    delete order.attempt;
    return;
  }
  requireResult(data.payment.amount === order.total && Array.isArray(data.tickets));
  if (data.payment.status === 'failed') {
    requireResult(data.order_status === 'reserved' && !data.tickets.length);
    order.declined = true;
  } else {
    requireResult(data.payment.status === 'succeeded' && data.order_status === 'paid' &&
      data.tickets.length === order.places.length && new Set(data.tickets.map(t => t.id)).size === order.places.length);
    const tickets = order.places.map(place => {
      const t = data.tickets.find(t => String(t.seat_id) === place.id);
      requireResult(typeof t?.id === 'string' && t.id && t.status === 'issued' && t.order_id === order.id &&
        t.session_id === order.show.id && t.price === place.price);
      return {code: t.id, status: t.status, refundPending: t.refund_pending === true, place};
    });
    order.tickets = tickets;
    order.paidAt = data.payment.paid_at ?? data.tickets[0]?.issued_at ?? new Date().toISOString();
    order.status = 'paid';
    order.declined = false;
  }
  delete order.attempt;
}

function attemptId() {
  const bytes = crypto.getRandomValues(new Uint8Array(16));
  bytes[6] = (bytes[6] & 15) | 64;
  bytes[8] = (bytes[8] & 63) | 128;
  return Array.from(bytes, (b,i) => ([4,6,8,10].includes(i) ? '-' : '') + b.toString(16).padStart(2,'0')).join('');
}
