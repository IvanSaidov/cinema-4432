'use strict';

// The demo never sends requests. Its catalog and orders belong to this browser.
function createDemo() {
  const firstDay = new Date(Date.now() + 86400000 + 10800000);
  const films = [
    {id: 1, title: 'За северным ветром', genre: 'Приключения', duration_minutes: 115, age_rating: 12, art: 'north'},
    {id: 2, title: 'Свет в окне', genre: 'Драма', duration_minutes: 98, age_rating: 16, art: 'night'},
  ];
  const halls = [{id: 1, name: 'Зал 1', rows: 4, columns: 8}, {id: 2, name: 'Зал 2', rows: 5, columns: 8}];
  const shows = [];
  for (let day = 0; day < 3; day++) {
    const date = new Date(firstDay.getTime() + day * 86400000).toISOString().slice(0, 10);
    for (const [film_id, hall_id, time, price] of [[1,2,'18:30',450], [2,1,'19:15',550], [1,2,'21:00',600]]) {
      shows.push({id: shows.length + 1, film_id, hall_id,
        starts_at: date + 'T' + time + ':00+03:00', base_price: price.toFixed(2)});
    }
  }
  return {films, halls, shows, orders: [], sequence: 100};
}

function demoSeats(show) {
  const room = db.halls.find(item => item.id === show.hall_id);
  const states = new Map();
  if (show.id <= 9 && show.id !== 3) {
    states.set('1', 'sold');
    states.set('2', 'sold');
    states.set('12', 'reserved');
  }
  for (const order of db.orders) {
    if (order.show.id !== show.id) continue;
    if (['paid','partially_refunded'].includes(order.status) || (order.status === 'reserved' && order.expires > Date.now())) {
      for (const place of order.places) {
        if (order.tickets.some(t => t.place.id === place.id && t.status === 'cancelled')) continue;
        states.set(place.id, order.status === 'reserved' ? 'reserved' : 'sold');
      }
    }
  }
  return roomSeats(room).map(seat => ({...seat,
    status: show.id === 3 ? 'sold' : states.get(String(seat.id)) || 'available',
  }));
}

function roomSeats(room) {
  return room.seats ??= Array.from({length:room.rows * room.columns}, (_, i) => ({
    id:i+1, hall_id:room.id, row_number:Math.floor(i / room.columns)+1, seat_number:i % room.columns+1,
    seat_type:Math.floor(i / room.columns) === 2 && [3,4,5,6].includes(i % room.columns+1) ? 'vip' : 'standard',
  }));
}

function demoRequest(action, fields) {
  if (action === 'find_customer') {
    if (fields.email.toLowerCase() !== 'anna@example.org') throw Object.assign(new Error(messages.CUSTOMER_NOT_FOUND), {status:404});
    return {id:2, name:'Анна Волкова', email:'anna@example.org'};
  }
  if (action === 'movies') return structuredClone(db.films);
  if (action === 'sessions') return db.shows.map(show => {
    const seats = demoSeats(show);
    return {...show, hall_name: db.halls.find(h => h.id === show.hall_id).name,
      total_seats: seats.length, available_seats: seats.filter(s => s.status === 'available').length};
  });
  const show = db.shows.find(s => s.id === Number(fields.session_id));
  if (!show) throw Object.assign(new Error('Сеанс не найден.'), {status: 404});
  const seats = demoSeats(show);
  if (action === 'seats') return seats;
  if (action !== 'reserve') throw new Error('Неизвестная операция.');
  const ids = fields.seat_ids.split(',').map(Number);
  if (ids.length > maxSeats) throw Object.assign(new Error(limitNotice), {status:400});
  if (Date.parse(show.starts_at) <= Date.now() || !ids.length || new Set(ids).size !== ids.length ||
      ids.some(id => !seats.some(s => s.id === id && s.status === 'available'))) {
    throw Object.assign(new Error('Места недоступны.'), {status: 409});
  }
  const price = Math.round(Number(show.base_price) * 100);
  return {id: 'D' + (++db.sequence), status: 'reserved', session_id: show.id, items: ids.map(seat_id => ({seat_id, price})),
    total_amount: ids.length * price,
    expires_at: new Date(Math.min(Date.now() + reserveMs, Date.parse(show.starts_at))).toISOString()};
}


let nextDemoPayment = 'succeeded';
function demoCheckout(action, fields) {
  function reject(code) {
    throw Object.assign(new Error(messages[code]), {code, status: 409});
  }
  if (action === 'compensate_payment') {
    const order = db.orders.find(o => o.id === fields.order_id && o.compensationKey === fields.attempt_id);
    if (!order?.unapplied) reject('PAYMENT_NOT_FOUND');
    return {order_id:order.id, status:'succeeded', ticket_id:null, amount:order.total};
  }
  if (action === 'pay' || action === 'cancel') {
    const order = db.orders.find(o => o.id === fields.order_id);
    if (!order) reject('ORDER_NOT_FOUND');
    if (order.status === 'cancelled' && action === 'cancel') return {id: order.id, status: 'cancelled'};
    if (order.status !== 'reserved' || order.expires <= Date.now()) reject('RESERVATION_EXPIRED');
    if (action === 'cancel') return {id: order.id, status: 'cancelled'};
    if (Date.parse(order.show.starts_at) <= Date.now()) reject('SESSION_ALREADY_STARTED');
    const status = nextDemoPayment;
    nextDemoPayment = 'succeeded';
    const fail = status !== 'succeeded';
    return {
      order_id: order.id, order_status: fail ? 'reserved' : 'paid',
      payment: {id: fields.attempt_id, amount: order.total, status},
      tickets: fail ? [] : order.places.map(place => ({
        id: order.id + '-' + place.id, seat_id: Number(place.id), order_id: order.id,
        session_id: order.show.id, price: place.price, status: 'issued', issued_at: new Date().toISOString(),
      })),
    };
  }
  const order = db.orders.find(o => o.tickets.some(t => t.code === fields.ticket_id));
  if (!order) reject('TICKET_NOT_FOUND');
  const ticket = order.tickets.find(t => t.code === fields.ticket_id);
  if (ticket.status === 'used') reject('TICKET_ALREADY_USED');
  if (ticket.status === 'cancelled') reject('TICKET_CANCELLED');
  if (action === 'validate_ticket' && Number(fields.session_id) !== order.show.id) reject('TICKET_SESSION_MISMATCH');
  if (action === 'validate_ticket') return {id: ticket.code, status: 'used', order_id: order.id,
    seat_id: Number(ticket.place.id), session_id: order.show.id, used_at: new Date().toISOString()};
  if (action !== 'refund') reject('INVALID_PARAMETER');
  if (Date.parse(order.show.starts_at) <= Date.now()) reject('SESSION_ALREADY_STARTED');
  const last = order.tickets.every(t => t === ticket || t.status === 'cancelled');
  return {status:'succeeded', ticket_id: ticket.code, order_id: order.id, amount: ticket.place.price, refunded_at: new Date().toISOString(),
    ticket_status: 'cancelled', order_status: last ? 'refunded' : 'partially_refunded'};
}
