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
  click('#book');
  q('#book').click();
  await delay();
}
async function refund() {
  click('.ticket button');
  click('#agree');
  await delay();
}
async function control(code, expected) {
  await go('#control');
  q('input').value = code;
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
  check(db.orders[0].status === 'paid' && all('.ticket code').length === 2,'Partial refund');
  check(all('.ticket-qr').length === 2, 'Cancelled QR still visible');
  await asRole('controller');
  await control('D101-4','аннулирован');
  await control('D101-5','разрешён');
  await control('D101-5','уже использован');
  await asRole('viewer');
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
  await asRole('viewer');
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
  check(posts[2] === posts[3] && posts[2].startsWith('action=pay&order_id=abc&attempt_id='),'Retry ID');
  check(q('aside .warning') && !q('.ticket') && db.orders[0].declined,'Declined payment');
  click('aside .primary');
  await delay();
  check(posts[4] !== posts[3] && all('.ticket').length === 2,'New attempt');
  check(decodeTicketImage(q('.ticket-qr')) === 'T5', 'CGI ticket ID');
  await refund();
  await control('T6','разрешён');
  check(posts[5] === 'action=refund&ticket_id=T5' && posts[6] === 'action=validate_ticket&ticket_id=T6','Ticket params');
  await go('#schedule');
  click('[data-day="2099-12-03"]');
  click('[data-session="2"]');
  await delay();
  check(q('#session-label').textContent.includes('недоступен'),'404');
}

(async () => {
  try {
    await delay();
    if (demoMode) await checkDemo();
    else await checkCgi();
    document.body.dataset.outcome ||= 'PASS';
  } catch (e) {
    document.body.dataset.outcome = e.message + ' at ' + e.stack.split('\n')[1] + ' ' + page.textContent.slice(-170);
  }
})();
