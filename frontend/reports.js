'use strict';

const percent = new Intl.NumberFormat('ru-RU', {style:'percent', maximumFractionDigits:1});

function reportData(from, to) {
  const undated = !from && !to;
  let missing = false;
  function inRange(timestamp) {
    if (!timestamp || !Number.isFinite(Date.parse(timestamp))) {
      missing = true;
      return undated;
    }
    const day = days.format(new Date(timestamp));
    return (!from || day >= from) && (!to || day <= to);
  }

  // A refund can happen on a different day from the original sale.
  const sales = new Map();
  for (const order of db.orders) {
    if (!order.tickets.length) continue;
    const paid = inRange(order.paidAt);
    for (const t of order.tickets) {
      const refunded = t.status === 'cancelled' && inRange(t.refundedAt);
      const used = t.status === 'used' && inRange(t.usedAt);
      if (!paid && !refunded && !used) continue;
      const title = order.show.film.title;
      const id = order.show.film.id;
      const row = sales.get(id) ?? {title, sold:0, gross:0, returned:0, refunds:0, visits:0};
      if (paid) {
        row.sold++;
        row.gross += t.place.price;
      }
      if (refunded) {
        row.returned++;
        row.refunds += t.place.price;
      }
      if (used) row.visits++;
      sales.set(id, row);
    }
  }
  const totals = {sold:0, gross:0, returned:0, refunds:0, visits:0};
  for (const row of sales.values()) {
    for (const key of Object.keys(totals)) totals[key] += row[key];
  }

  // Occupancy uses the date of the performance and the actual seat map.
  const halls = new Map();
  for (const show of db.shows) {
    if (!inRange(show.starts_at)) continue;
    const seats = demoSeats(show);
    const room = db.halls.find(h => h.id === show.hall_id);
    const row = halls.get(room.id) ?? {name:room.name, shows:0, capacity:0, occupied:0};
    row.shows++;
    row.capacity += seats.length;
    row.occupied += seats.filter(s => s.status === 'sold').length;
    halls.set(room.id, row);
  }
  const rooms = [...halls.values()].sort((a,b) => a.name.localeCompare(b.name, 'ru', {numeric:true}));
  const capacity = rooms.reduce((sum,h) => sum + h.capacity, 0);
  const occupied = rooms.reduce((sum,h) => sum + h.occupied, 0);
  return {sales:[...sales.values()], totals, rooms, capacity, occupied, missing};
}

function reportTable(rows) {
  const wrap = element('div', 'table-wrap');
  const table = element('table', 'sales-table');
  const header = table.createTHead().insertRow();
  for (const title of ['Фильм','Билеты','Продажи','Возвраты, шт.','Возвраты, ₽','Итого','Проходы']) {
    header.append(element('th', '', title));
  }
  const body = table.createTBody();
  for (const data of rows) {
    const row = body.insertRow();
    row.append(element('th', '', data.title));
    for (const value of [data.sold, rubles(data.gross), data.returned, rubles(data.refunds),
      rubles(data.gross - data.refunds), data.visits]) {
      const cell = row.insertCell();
      cell.dataset.title = header.cells[cell.cellIndex].textContent;
      cell.textContent = value;
    }
  }
  wrap.append(table);
  return wrap;
}

function renderReport(output, from, to) {
  output.replaceChildren();
  if (from && to && from > to) {
    output.append(element('p', 'warning', 'Начало периода не может быть позже его окончания.'));
    return;
  }
  const {sales, totals, rooms, capacity, occupied, missing} = reportData(from, to);
  const stats = element('div', 'tickets metrics');
  stats.append(panel(rubles(totals.gross), 'Продажи · билетов ' + totals.sold),
    panel(rubles(totals.refunds), 'Возвраты · билетов ' + totals.returned),
    panel(rubles(totals.gross - totals.refunds), 'Выручка за вычетом возвратов'),
    panel(capacity ? percent.format(occupied / capacity) : '—', 'Заполняемость залов'));
  output.append(stats, element('h2', '', 'Продажи и возвраты'),
    element('p', 'muted', 'Каждая операция учитывается по дате её выполнения. В расчёт входят заказы из этой демоверсии.'));
  if (missing) output.append(element('p', 'warning', 'Операции старой версии без даты учитываются только за всё время.'));
  if (sales.length) output.append(reportTable(sales));
  else output.append(element('p', 'panel muted', 'За этот период операций нет.'));

  output.append(element('h2', '', 'Заполняемость по залам'),
    element('p', 'muted', 'По дате сеанса. Учитываются проданные места, включая изначально занятые места демозала. Временные резервы исключены.'));
  if (!rooms.length) output.append(element('p', 'panel muted', 'В выбранный период сеансов нет.'));
  for (const room of rooms) {
    const item = element('article', 'panel occupancy');
    const line = element('div', 'split');
    const pct = room.occupied / room.capacity;
    line.append(element('h3', '', room.name), element('strong', '', percent.format(pct)));
    const meter = element('progress');
    meter.setAttribute('aria-label', 'Заполняемость · ' + room.name);
    meter.max = room.capacity;
    meter.value = room.occupied;
    item.append(line, meter, element('p', 'muted',
      'Продано ' + room.occupied + ' из ' + room.capacity + ' мест · сеансов ' + room.shows));
    output.append(item);
  }
}

function reportPage() {
  const filter = element('form', 'panel actions filters');
  const output = element('div', 'stack report');
  output.setAttribute('aria-live', 'polite');
  function dateField(name, title) {
    const label = element('label', '', title);
    const input = element('input');
    input.type = 'date';
    input.name = name;
    label.append(input);
    filter.append(label);
    return input;
  }
  const from = dateField('from', 'Начало периода');
  const to = dateField('to', 'Конец периода');
  const refresh = () => renderReport(output, from.value, to.value);
  filter.append(element('button','primary','Сформировать'),
    button('Сегодня', () => { from.value = to.value = days.format(new Date()); refresh(); }),
    button('Всё время', () => { filter.reset(); refresh(); }));
  filter.onsubmit = event => {
    event.preventDefault();
    refresh();
  };
  page.append(filter, element('small', 'muted', 'Период включает обе даты по Москве. Оставьте даты пустыми, чтобы увидеть все операции.'), output);
  refresh();
}
