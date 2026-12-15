'use strict';
const q = selector => document.querySelector(selector);
const all = selector => [...document.querySelectorAll(selector)];
const check = (ok, msg) => { if (!ok) throw new Error(msg); };
const click = selector => {
  const b = q(selector);
  check(b && !b.disabled,'Missing or disabled ' + selector);
  b.click();
};
const delay = () => new Promise(resolve => setTimeout(resolve,110));
async function go(hash) {
  location.hash = hash;
  await delay();
}
async function asRole(value) {
  const selector = q('#role');
  check(!selector.disabled, 'Role selector disabled');
  selector.value = value;
  selector.dispatchEvent(new Event('change'));
  await delay();
  check(document.body.dataset.role === value, 'Change to ' + value);
}
async function reserve(ids) {
  click('[data-session="1"]');
  await delay();
  for (const id of ids) click('[data-seat="' + id + '"]');
  if (role === 'cashier' && !selectedCustomer) {
    click('#find-customer');
    await delay();
  }
  click('#book');
  q('#book').click();
  await delay();
}
async function refund() {
  click('.ticket button');
  click('#agree');
  await delay();
}
async function control(code, expected, sessionId = '1') {
  await go('#control');
  q('#page [name=session_id]').value = sessionId;
  q('#page input').value = code;
  click('form .primary');
  await delay();
  check(page.textContent.includes(expected),expected);
}
async function pay() {
  click('#page a.action');
  await delay();
  click('aside .primary');
  await delay();
}

async function checkDemo() {
  check(q('[data-session="3"]').disabled,'Sold out');
  await go('#admin/reports');
  check(!q('.report') && !q('#catalog').hidden, 'Viewer entered admin');
  await go('#control');
  check(!q('.qr-upload') && !q('#catalog').hidden, 'Viewer entered controller');
  click('[data-session="1"]');
  await delay();
  const free = all('.seat:not(:disabled)');
  check(q('.seat.vip') && free.length > 10, 'VIP seats');
  free.slice(0,11).forEach(n => n.click());
  check(selections.size === 10 && q('#status').textContent.includes('10 мест') &&
    free[10].getAttribute('aria-pressed') === 'false', 'Limit');
  free.slice(0,10).forEach(n => n.click());
  await reserve([4,5,6]);
  check(db.orders.length === 1 && db.orders[0].total === 135000,'Multiple seats');
  check(q('time').textContent === '15:00','Countdown');
  check(readState().orders[0].expires === db.orders[0].expires,'Saved deadline');
  click('aside .action');
  await delay();
  click('aside button:not(.primary)');
  await delay();
  check(q('aside .warning') && !db.orders[0].tickets.length,'Decline');
  click('aside .primary');
  await delay();
  check(all('.ticket code').length === 3,'Tickets');
  const codes = all('.ticket-qr').map(canvas => decodeTicketImage(canvas));
  check(codes.join(',') === 'D101-4,D101-5,D101-6', 'QR round trip');
  check(decodeTicketImage(ticketCanvas('T-0b53df01-4cc7-4690-8991-23d36d319950')) ===
    'T-0b53df01-4cc7-4690-8991-23d36d319950', 'Long ticket ID');
  check(q('.download-qr').href.startsWith('data:image/png;base64,'), 'QR download');
  check(document.documentElement.scrollWidth <= innerWidth,'Mobile layout');
  await refund();
  check(db.orders[0].status === 'partially_refunded' && all('.ticket code').length === 2,'Partial refund');
  check(all('.ticket-qr').length === 2, 'Cancelled QR still visible');
  await asRole('controller');
  await control('D101-4','аннулирован');
  await control('D101-5','другой сеанс','2');
  await control('D101-5','разрешён');
  await control('D101-5','уже использован');
  await asRole('customer');
  await go('#schedule');
  await reserve([4]);
  check(q('[data-seat="5"]').disabled && q('[data-seat="6"]').disabled,'Only refunded seat free');
  click('aside button');
  click('#agree');
  await delay();
  check(db.orders[0].status === 'cancelled','Cancel');
  await go('#schedule');
  await reserve([4]);
  db.orders[0].expires = Date.now() - 10;
  tick();
  check(db.orders[0].status === 'expired' && !q('time'),'Expiry');
  await go('#schedule');
  await reserve([4]);
  await pay();
  await refund();
  check(db.orders[0].status === 'refunded','Full refund');
  await asRole('admin');
  await go('#admin/reports');
  check(q('.metrics').textContent.includes('900'),'Net sales');
  check(q('.sales-table') && all('.occupancy').length === 2, 'Detailed report');
  const totals = reportData('', '');
  const filtered = reportData('', '', '1');
  check(filtered.capacity === 96 && filtered.totals.gross === 0 && filtered.rooms[0].reserved === 3,'Hall filter');
  check(totals.totals.gross === 180000 && totals.totals.refunds === 90000 &&
    totals.totals.visits === 1 && totals.totals.sold === 4, 'Revenue, refunds and visits');
  check(totals.capacity === 336 && totals.occupied === 58, 'Occupancy');
  const old = db.orders[0];
  const saved = [old.paidAt, old.tickets[0].refundedAt];
  old.paidAt = '2024-12-01T20:59:59Z';
  old.tickets[0].refundedAt = '2024-12-01T21:00:00Z';
  const first = reportData('2024-12-01', '2024-12-01');
  const next = reportData('2024-12-02', '2024-12-02');
  check(first.totals.gross === 45000 && !first.totals.refunds &&
    next.totals.refunds === 45000 && !next.totals.gross && !next.capacity,'Moscow day boundary');
  [old.paidAt, old.tickets[0].refundedAt] = saved;
  q('[name=from]').value = '2099-01-02';
  q('[name=to]').value = '2099-01-01';
  click('.filters .primary');
  check(q('.report .warning'), 'Invalid dates');
  q('[name=from]').value = '2099-01-01';
  click('.filters .primary');
  check(!q('.occupancy') && !q('.sales-table'), 'Empty report');
  click('.filters button:last-child');
  check(q('.occupancy') && q('.sales-table'), 'Reset period');
  for (const key of ['films','halls','shows']) {
    await go('#admin/' + key);
    const count = db[key].length;
    click('#page .primary');
    for (const input of all('input[type=text]')) input.value = 'Пример';
    if (key === 'shows') {
      q('[name=time]').value = db.shows[0].starts_at.slice(0,16);
      q('[name=hall_id]').value = '2';
      click('form .primary');
      check(q('.warning').textContent.includes('пересекаются'),'Show overlap');
      q('[name=time]').value = '2099-12-01T12:00';
    }
    click('form .primary');
    check(db[key].length === count + 1,'Create ' + key);
    click('#page article:last-child button');
    click('form .primary');
    check(!q('#page form'),'Edit ' + key);
    click('#page article:last-child button:last-child');
    click('#agree');
    await delay();
    check(db[key].length === count,'Delete ' + key);
  }
  await asRole('cashier');
  const lookup = async value => {
    q('#lookup input').value = value;
    click('#lookup button');
    await delay();
  };
  await lookup('X0');
  check(q('#lookup .warning').textContent.includes('не найден'), 'Bad lookup');
  await lookup('d101-5');
  check(q('.ticket-qr') && all('.ticket-qr').length === 1, 'Cashier lookup by ticket');
  await go('#home');
  await lookup('№ D101');
  check(page.textContent.includes('D101'), 'Cashier lookup by order');
  await go('#home');
  await reserve([4]);
  check(db.orders[0].channel === 'cashier', 'Sales channel');
  await pay();
  const sale = db.orders[0];
  check(q('.ticket-qr') && sale.status === 'paid', 'Cashier sale');
  await asRole('customer');
  await go(orderUrl(sale));
  check(!q('.ticket-qr') && !page.textContent.includes(sale.id), 'Viewer sees cashier sale');
  await asRole('cashier');
  await lookup(sale.id);
  await refund();
  check(sale.status === 'refunded','Cashier refund');
  await go('#home');
  await reserve([4]);
  click('aside button');
  click('#agree');
  await delay();
  check(db.orders[0].status === 'cancelled','Cashier cancellation');
  await go('#home');
  await reserve([4]);
  click('aside .action');
  await delay();
  click('aside button:last-of-type');
  await delay();
  check(db.orders[0].unapplied && q('.compensation') && !q('.ticket-qr') && !q('aside .action'), 'Demo compensation');
  await asRole('controller');
  const imageField = q('input[type=file]');
  const files = new DataTransfer();
  const active = db.orders.find(o => o.id === 'D101').tickets.find(t => t.status === 'issued');
  const bytes = atob(ticketCanvas(active.code).toDataURL().split(',')[1]);
  const png = Uint8Array.from(bytes, c => c.charCodeAt(0));
  files.items.add(new File([png], 'demo.png', {type:'image/png'}));
  imageField.files = files.files;
  await imageField.onchange();
  check(q('#page input').value === active.code && active.status === 'issued',
    'QR read must not admit until explicitly confirmed');
  check(!posts.length,'Demo sent HTTP requests');
}

async function checkCgi() {
  check(q('#role').closest('label').hidden && q('nav a[href="#admin"]').hidden, 'Demo role leaked into CGI');
  check(q('[data-day="2099-12-02"]') && q('[data-session]').textContent.includes('00:15'),'Moscow date');
  check(role === 'customer' && gets.includes('action=orders'),'Server identity and history');
  await go('#orders');
  check(page.textContent.includes('Заказов пока нет'), 'Empty history');
  const snapshot = {id:testUUID,customer_id:1,session_id:1,status:'partially_refunded',total_amount:110000,
    items:[5,6].map(seat_id => ({seat_id,price:55000})),
    tickets:[{id:'T5',seat_id:5,status:'cancelled'},{id:'T6',seat_id:6,status:'used'}]};
  historyData = [snapshot, {...snapshot,customer_id:99,id:'933434fe-55d0-41fb-8d55-597adc822fb2'}];
  click('#page button');
  await delay();
  check(db.orders.length === 1 && db.orders[0].tickets[1].status === 'used' &&
    db.orders[0].places[0].vip && !db.orders[0].places[1].vip, 'Filtered history and seat types');
  await go(orderUrl(snapshot));
  check(!q('.ticket-qr') && page.textContent.includes('Проход выполнен'), 'Used QR hidden');
  const held = await orderSnapshot(testUUID, {...snapshot, tickets:[snapshot.tickets[0],
    {...snapshot.tickets[1],status:'issued',refund_pending:true}]});
  page.replaceChildren();
  orderPage(held);
  check(!q('.ticket-qr') && page.textContent.includes('Возврат обрабатывается'), 'Pending refund hidden');
  historyData = [];
  await go('#orders');
  await go('#schedule');
  await reserve([4,5,6]);
  check(posts.length === 1 && posts[0] === 'action=reserve&session_id=1&seat_ids=4,5,6','POST');
  check(!db.orders.length && q('[data-seat="4"]').disabled && selections.size === 2,'Conflict');
  click('#book');
  await delay();
  check(q('time').textContent === '06:00' && db.orders[0].total === 110000,'CGI price and expiry');
  await pay();
  check(q('aside .warning') && !q('.ticket'),'Unconfirmed payment');
  click('aside .primary');
  await delay();
  check(posts[2] === posts[3] && posts[2].startsWith('action=pay&order_id=' + testUUID + '&attempt_id='),'Retry ID');
  check(q('aside .warning') && !q('.ticket') && db.orders[0].declined,'Declined payment');
  click('aside .primary');
  await delay();
  check(posts[4] !== posts[3] && all('.ticket').length === 2,'New attempt');
  check(decodeTicketImage(q('.ticket-qr')) === 'T5', 'CGI ticket ID');
  await refund();
  check(posts[5] === 'action=refund&ticket_id=T5' && q('.partially_refunded'), 'Partial refund');
  await go('#orders');
  q('#page [name=lookup]').value = testUUID;
  click('#page .lookup button');
  await delay();
  check(gets.includes('action=order&order_id=' + testUUID) && all('.ticket-qr').length === 1,'Restore order');
  replay = true;
  const repeated = db.orders[0];
  repeated.status = 'reserved';
  repeated.tickets = [];
  repeated.attempt = attemptId();
  const priorReads = gets.length;
  await updateOrder(repeated,'pay');
  check(gets.slice(priorReads).includes('action=order&order_id=' + testUUID) &&
    repeated.status === 'partially_refunded' && all('.ticket-qr').length === 1,'Payment replay re-reads order');
  replay = false;
  await go('#control');
  check(!q('#page [name=session_id]'),'Customer cannot enter control');

  await go('#schedule');
  click('[data-day="2099-12-03"]');
  click('[data-session="2"]');
  await delay();
  check(q('#session-label').textContent.includes('недоступен'),'404');
  await signOut();
  click('#account-button');
  click('#account-switch');
  const hint = q('#password-hint');
  check(!hint.hidden && hint.textContent.includes('8 символов'), 'Registration hint');
  const beforeRegister = posts.length;
  const password = q('#account [name=password]');
  function typePassword(value) {
    password.value = value;
    password.dispatchEvent(new Event('input', {bubbles:true}));
  }
  for (const [value, expected] of [['123','ещё 5 символов'], ['123456','ещё 2 символа'],
    ['1234567','ещё 1 символ.'], ['тес','ещё 2 латинские буквы']]) {
    typePassword(value);
    check(hint.textContent.includes(expected) && password.getAttribute('aria-invalid') === 'true',
      'Live password length hint');
  }
  for (const value of ['12345678', 'тест', 'Я'.repeat(512)]) {
    typePassword(value);
    check(hint.textContent.includes('подходит') && !password.hasAttribute('aria-invalid'), 'Valid length');
  }
  typePassword('');
  check(hint.textContent.includes('8 символов') && !password.hasAttribute('aria-invalid'), 'Empty password hint');
  typePassword('123');
  click('#account-switch');
  check(hint.hidden && !hint.textContent && !password.value && !password.hasAttribute('aria-invalid'), 'Reset on login');
  click('#account-switch');
  q('#account [name=email]').value = 'test@example.org';
  q('#account [name=name]').value = 'Я'.repeat(101);
  password.value = 'fake-password';
  click('#account-submit');
  check(posts.length === beforeRegister && q('#auth-error').textContent.includes('200 байт'), 'Name byte limit');
  q('#account [name=name]').value = 'Иван';
  for (const [value, expected] of [['123','ещё 5 символов'], ['1234567','короткий'], ['Я'.repeat(513),'длинный']]) {
    password.value = value;
    click('#account-submit');
    check(posts.length === beforeRegister && hint.textContent.includes(expected) &&
      document.activeElement === password && !q('#auth-error').textContent,
      'Invalid password must not be sent');
  }
  for (const [email, expected] of [['invalid@example.org','INVALID_PARAMETER'], ['taken@example.org','уже зарегистрирована']]) {
    q('#account [name=email]').value = email;
    password.value = 'fake-password';
    click('#account-submit');
    await delay();
    check(q('#auth-error').textContent.includes(expected) && !password.value, 'Registration rejection ' + email);
  }
  q('#account [name=email]').value = 'test@example.org';
  password.value = 'тест';
  click('#account-submit');
  await delay();
  const reg = new URLSearchParams(posts.at(-1));
  check(reg.get('action') === 'register' && reg.get('name') === 'Иван' && !reg.has('role') &&
    reg.get('password') === 'тест' && q('#password-hint').hidden && q('#auth-error').textContent.includes('Аккаунт создан'), 'Register');
  click('#account-close');
  await signIn('controller');
  await control('T6','разрешён');
  check(page.textContent.includes('Премьера · Зал А · Ряд 1, место 6'), 'Controller info');
  admission = {session_id:2};
  await control('T6','не подтверждён');
  admission = {};
  check(posts.at(-1) === 'action=validate_ticket&ticket_id=T6&session_id=1','Ticket params');
  await signOut();
  await signIn('admin');
  await adminChecks();
  await go('#admin/reports');
  q('[name=from]').value = '2026-12-01';
  q('[name=to]').value = '2026-12-31';
  q('[name=hall_id]').value = '7';
  click('.filters .primary');
  await delay();
  check(gets.includes('action=reports&date_from=2026-12-01&date_to=2026-12-31&hall_id=7') &&
    q('.metrics').textContent.includes('50'), 'Server report');
  reportSummary = {session_count:0,capacity:0,sold_seats:0,reserved_seats:0,
    sales_amount:0,refund_amount:100000,net_revenue:-100000,occupancy_percent:0};
  click('.filters .primary');
  await delay();
  check(all('.metrics h2')[6].textContent === rubles(-100000) && all('.metrics h2')[7].textContent.includes('0'), 'Refund outside sales period');
  reportSummary.net_revenue = 0;
  click('.filters .primary');
  await delay();
  check(q('.report .warning'), 'Inconsistent server totals');
  await signOut();
  await signIn('cashier');
  q('#customer-email').value = 'missing@example.org';
  click('#find-customer');
  await delay();
  check(!selectedCustomer && q('#customer-result').textContent.includes('не найден'), 'Missing buyer');
  q('#customer-email').value = 'anna@example.org';
  click('[data-day="2099-12-02"]');
  click('#find-customer');
  await delay();
  check(selectedCustomer?.id === 2, 'Cashier lookup');
  q('#customer-email').value = 'other@example.org';
  q('#customer-email').dispatchEvent(new Event('input'));
  check(!selectedCustomer, 'Changed email resets selection');
  q('#customer-email').value = 'anna@example.org';
  await reserve([5,6]);
  check(posts.at(-1) === 'action=reserve&session_id=1&seat_ids=5,6&customer_id=2','Cashier request');
  failedApply = true;
  maintenance = true;
  await pay();
  const suspended = posts.at(-1);
  check(q('aside .warning').textContent.includes('профилактика') && !q('.ticket-qr'), 'Maintenance');
  maintenance = false;
  click('aside .primary');
  await delay();
  check(posts.at(-1) === suspended, 'Maintenance retry ID');
  check(q('.compensation') && !q('aside .primary') && !q('.ticket-qr'), 'Unapplied payment');
  const attempt = new URLSearchParams(posts.at(-1)).get('attempt_id');
  click('.compensate-box button');
  click('#agree');
  await delay();
  check(posts.at(-1) === 'action=compensate_payment&order_id=' + testUUID + '&attempt_id=' + attempt &&
    page.textContent.includes('Компенсация выполнена'), 'Cashier compensation');
  let release;
  holdHistory = new Promise(resolve => { release = resolve; });
  historyData = [snapshot];
  await go('#orders');
  await signOut();
  release();
  await delay();
  check(!db.orders.length && !q('.order-link'), 'Late response after logout');
  await signIn('customer');
  check(db.orders.length === 1 && db.orders[0].tickets[1].status === 'used','History restored after login');
  await signOut();
  check(!JSON.stringify([localStorage,sessionStorage]).includes('fake-password'), 'Password saved');
}

async function adminChecks() {
  check(!q('nav [href="#admin"]').hidden && gets.includes('action=halls'), 'Admin access');
  const action = () => new URLSearchParams(posts.at(-1));
  async function submit(name) {
    click('#page form .primary');
    await delay();
    check(action().get('action') === name, name);
  }
  async function remove(name) {
    click('#page article:last-child .actions button:last-child');
    click('#agree');
    await delay();
    check(action().get('action') === name, name);
  }
  await go('#admin/films');
  click('#page .primary');
  q('[name=title]').value = 'Фильм';
  q('[name=genre]').value = 'Драма';
  await submit('save_film');
  check(!action().has('id'), 'Create omits id');
  click('#page article .actions button');
  await submit('save_film');
  check(action().get('id') === '1', 'Edit uses id');
  rejectAdmin = 'OBJECT_IN_USE';
  await remove('delete_film');
  check(q('#page .warning') && db.films.length === 1, 'No optimistic deletion');
  rejectAdmin = null;
  await go('#admin/shows');
  click('#page .primary');
  q('[name=time]').value = '2099-12-01T20:45';
  await submit('create_session');
  check(action().get('starts_at') === '2099-12-01T20:45:00+03:00' && action().get('base_price') === '450.00','MSK / rubles');
  click('#page article .actions button');
  rejectAdmin = 'SESSION_OVERLAP';
  await submit('move_session');
  check(q('#page .warning').textContent.includes('зал') && !action().has('film_id') && !action().has('hall_id'), 'Move conflict');
  rejectAdmin = null;
  await submit('move_session');
  await remove('delete_session');
  await go('#admin/halls');
  click('#page .primary');
  q('#page [name=name]').value = 'Малый';
  await submit('save_hall');
  check(!action().has('id'), 'New hall');
  await remove('delete_hall');
  await go('#admin/halls/7');
  check(q('[data-place="4"].vip') && gets.includes('action=hall_seats&hall_id=7'), 'VIP in editor');
  q('[name=seat_type]').value = 'vip';
  await submit('add_seat');
  check(action().get('hall_id') === '7' && action().get('seat_type') === 'vip','Seat creation');
  click('[data-place="4"]');
  q('[name=seat_type]').value = 'standard';
  await submit('update_seat');
  check(action().get('seat_id') === '4' && !action().has('hall_id'), 'Seat change');
  click('[data-place="4"]');
  click('.seat-editor .danger');
  click('#agree');
  await delay();
  check(posts.at(-1) === 'action=delete_seat&seat_id=4', 'Seat deletion');
}

async function signOut() {
  click('#account-button');
  await delay();
  check(posts.at(-1) === 'action=logout' && role === 'guest' && !db.orders.length,'Logout');
}
async function signIn(who) {
  click('#account-button');
  q('#account [name=email]').value = who + '@example.org';
  q('#account [name=password]').value = 'fake-password';
  click('#account-submit');
  await delay();
  check(role === who && !q('#account').open && !q('#account [name=password]').value, 'Login ' + who);
}

(async () => {
  try {
    await delay();
    if (demoMode) await checkDemo();
    else if (legacy) {
      check(role === 'guest' && q('#account-status').textContent.includes('не подключён'), 'Unavailable me');
      click('[data-session="1"]');
      await delay();
      click('[data-seat="5"]');
      click('#book');
      check(q('#account').open && !posts.length && !q('#hall').hidden, 'Catalog on old CGI');
      click('#account-switch');
      q('#account [name=name]').value = 'Иван';
      q('#account [name=email]').value = 'test@example.org';
      q('#account [name=password]').value = 'fake-password';
      click('#account-submit');
      await delay();
      check(q('#auth-error').textContent.includes('Регистрация пока недоступна'), 'Unavailable registration');
    } else await checkCgi();
    document.body.dataset.outcome ||= 'PASS';
  } catch (e) {
    document.body.dataset.outcome = e.message + ' at ' + e.stack.split('\n')[1] + ' ' + page.textContent.slice(-170);
  }
})();
