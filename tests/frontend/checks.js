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
  check(document.documentElement.scrollWidth <= innerWidth,'Mobile layout');
  await refund();
  check(db.orders[0].status === 'paid' && all('.ticket code').length === 2,'Partial refund');
  await control('D101-4','аннулирован');
  await control('D101-5','разрешён');
  await control('D101-5','уже использован');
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
  await go('#admin/reports');
  check(q('.tickets').textContent.includes('900'),'Net sales');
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
  check(!posts.length,'Demo sent HTTP requests');
}

async function checkCgi() {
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
