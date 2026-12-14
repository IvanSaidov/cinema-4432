'use strict';

const validOrderId = value => /^[a-f\d]{8}-(?:[a-f\d]{4}-){3}[a-f\d]{12}$/i.test(value);

// Only the idempotency key survives a reload, never an auth token or ticket.
function paymentAttempt(order, value) {
  if (demoMode || !account) return;
  const key = 'cinema.attempt.' + account.id + '.' + order.id;
  try {
    if (value === null) sessionStorage.removeItem(key);
    else if (value) sessionStorage.setItem(key, value);
    else return sessionStorage.getItem(key) || undefined;
  } catch { /* Retry within the current page still uses order.attempt. */ }
}

async function orderSnapshot(id, data) {
  // Preliminary order reply: reservation fields plus tickets and optional payment.
  const source = data?.order ?? data;
  requireResult(source?.id === id && Array.isArray(source.items) && source.items.length &&
    Object.hasOwn(labels, source.status) && Number.isSafeInteger(source.total_amount));
  const previous = db.orders.find(item => item.id === id);
  let show = previous?.show ?? sessions.find(item => item.id === source.session_id);
  if (!show) {
    const s = data.session ?? asList(await requestApi('sessions')).find(s => s.id === source.session_id);
    requireResult(s?.id === source.session_id && Number.isFinite(Date.parse(s.starts_at)));
    show = {id:s.id, film:{id:s.film_id, title:s.film_title}, hall:{id:s.hall_id, name:s.hall_name},
      starts_at:s.starts_at};
  }
  requireResult(show.id === source.session_id);
  const needMap = source.items.some(i => !i.row_number || !i.seat_number);
  const seats = needMap && !previous ? asList(await requestApi('seats', {session_id:show.id})) : [];
  const places = source.items.map(i => {
    const seat = seats.find(s => s.id === i.seat_id);
    const old = previous?.places.find(p => p.id === String(i.seat_id));
    const row = i.row_number ?? old?.row ?? seat?.row_number;
    const number = i.seat_number ?? old?.number ?? seat?.seat_number;
    requireResult(row > 0 && number > 0 && Number.isSafeInteger(i.price) && i.price >= 0);
    return {id:String(i.seat_id), row, number, price:i.price};
  });
  const expires = Date.parse(source.expires_at);
  requireResult((source.status !== 'reserved' || Number.isFinite(expires)) &&
    places.reduce((sum,p) => sum + p.price,0) === source.total_amount);
  const order = {id, show, places, expires, total:source.total_amount, status:source.status,
    customerId:source.customer_id, tickets:[]};
  const payment = data.payment ?? source.payment;
  const prior = paymentAttempt(order);
  order.unapplied = payment?.status === 'unapplied' || Boolean(!payment &&
    (previous?.unapplied || prior === 'unapplied') && !['paid','refunded','partially_refunded'].includes(order.status));
  if (order.unapplied) return order;
  if (['paid','partially_refunded','refunded'].includes(order.status)) {
    const tickets = asList(data.tickets ?? source.tickets);
    requireResult(tickets.length === places.length);
    order.tickets = places.map(place => {
      const t = tickets.find(t => String(t.seat_id) === place.id);
      const code = t?.id ?? t?.ticket_id;
      requireResult(typeof code === 'string' && code && ['issued','used','cancelled'].includes(t.status)
        && (t.order_id == null || t.order_id === id) && (t.session_id == null || t.session_id === show.id));
      return {code, place, status:t.status};
    });
    requireResult(new Set(order.tickets.map(t => t.code)).size === places.length);
    const count = order.tickets.filter(t => t.status === 'cancelled').length;
    requireResult((order.status === 'refunded') === (count === places.length));
    if (count) order.status = count === places.length ? 'refunded' : 'partially_refunded';
  }
  if (order.status === 'reserved') {
    order.declined = payment?.status === 'failed';
    if (!order.declined && prior !== 'unapplied') order.attempt = previous?.attempt ?? prior;
  }
  return order;
}

let refreshOrderId;
let lastLookup = 0;
async function retrieveOrder(id) {
  refreshOrderId = undefined;
  const request = ++lastLookup;
  const version = identityVersion;
  const hash = location.hash;
  const stale = () => version !== identityVersion || request !== lastLookup || location.hash !== hash;
  page.replaceChildren(element('p','muted','Получаем заказ…'));
  try {
    const data = await requestApi('order', {order_id:id});
    if (stale()) return;
    const order = await orderSnapshot(id, data);
    if (stale()) return;
    db.orders = [order, ...db.orders.filter(item => item.id !== id)];
    route();
  } catch (e) {
    if (stale()) return;
    page.replaceChildren(panel('Заказ не загружен', e.message),
      button('Повторить запрос', () => retrieveOrder(id)), link('К заказам','#orders','muted'));
  }
}
