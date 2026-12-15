'use strict';

const percent = new Intl.NumberFormat('ru-RU', {style:'percent', maximumFractionDigits:1});

function reportData(from, to, hallId = '') {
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
    const idOfHall = order.show.hall.id ?? db.shows.find(s => s.id === order.show.id)?.hall_id;
    if (hallId && String(idOfHall) !== hallId) continue;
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
    if ((hallId && String(show.hall_id) !== hallId) || !inRange(show.starts_at)) continue;
    const seats = demoSeats(show);
    const room = db.halls.find(h => h.id === show.hall_id);
    const row = halls.get(room.id) ?? {name:room.name, shows:0, capacity:0, occupied:0, reserved:0};
    row.shows++;
    row.capacity += seats.length;
    row.reserved += seats.filter(s => s.status === 'reserved').length;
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

function renderReport(output, from, to, hallId) {
  output.replaceChildren();
  if (from && to && from > to) {
    output.append(element('p', 'warning', 'Начало периода не может быть позже его окончания.'));
    return;
  }
  const {sales, totals, rooms, capacity, occupied, missing} = reportData(from, to, hallId);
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
      'Продано ' + room.occupied + ' из ' + room.capacity + ' мест · в резерве ' + room.reserved + ' · сеансов ' + room.shows));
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
  const hallLabel = element('label', '', 'Кинозал');
  const select = element('select');
  select.name = 'hall_id';
  select.add(new Option('Все залы',''));
  hallLabel.append(select);
  filter.append(hallLabel);
  const refresh = () => demoMode ? renderReport(output, from.value, to.value, select.value)
    : loadServerReport(output, from.value, to.value, select.value);
  if (demoMode) {
    for (const room of db.halls) select.add(new Option(room.name, room.id));
  } else {
    from.required = to.required = true;
    to.value = days.format(new Date());
    from.value = to.value.slice(0, 8) + '01';
    requestApi('halls').then(data => {
      for (const room of asList(data)) select.add(new Option(room.name, room.id));
    }).catch(() => {
      select.disabled = true;
      hallLabel.append(element('small','warning','Список залов недоступен.'));
    });
  }
  filter.append(element('button','primary','Сформировать'),
    button('Сегодня', () => { from.value = to.value = days.format(new Date()); refresh(); }));
  if (demoMode) filter.append(button('Всё время', () => { filter.reset(); refresh(); }));
  filter.onsubmit = event => {
    event.preventDefault();
    refresh();
  };
  page.append(filter, element('small', 'muted', 'Даты включены по Москве. Продажи и возвраты учитываются по дню операции, заполняемость — по дню сеанса.'), output);
  refresh();
}

function readReport(data) {
  const values = data?.summary;
  for (const key of ['session_count','capacity','sold_seats','reserved_seats','sales_amount',
    'refund_amount','net_revenue']) requireResult(Number.isSafeInteger(values?.[key]));
  requireResult(values.session_count >= 0 && values.sales_amount >= 0 && values.refund_amount >= 0 &&
    values.capacity >= 0 && values.sold_seats >= 0 && values.reserved_seats >= 0 &&
    values.sold_seats + values.reserved_seats <= values.capacity &&
    values.sales_amount - values.refund_amount === values.net_revenue);
  const occupancy = values.occupancy_percent;
  requireResult(Number.isFinite(occupancy) && occupancy >= 0 && occupancy <= 100 && (values.capacity || occupancy === 0));
  return [
    [values.session_count, 'Сеансы'], [values.capacity, 'Мест на всех сеансах'],
    [values.sold_seats, 'Продано мест'], [values.reserved_seats, 'В резерве'],
    [rubles(values.sales_amount), 'Продажи'], [rubles(values.refund_amount), 'Возвраты'],
    [rubles(values.net_revenue), 'Итоговая выручка'],
    [percent.format(occupancy / 100), 'Заполняемость'],
  ];
}

let reportRequest = 0;
async function loadServerReport(output, from, to, hallId) {
  const version = ++reportRequest;
  if (!from || !to || from > to) {
    output.replaceChildren(element('p','warning','Проверьте начало и конец периода.'));
    return;
  }
  output.textContent = 'Запрашиваем отчёт…';
  const fields = {date_from:from, date_to:to};
  if (hallId) fields.hall_id = hallId;
  try {
    const data = await requestApi('reports', fields);
    if (version !== reportRequest) return;
    const metrics = element('div','tickets metrics');
    for (const [amount, label] of readReport(data)) metrics.append(panel(amount, label));
    output.replaceChildren(metrics);
  } catch (e) {
    if (version === reportRequest) output.replaceChildren(element('p','warning',
      e.status ? e.message : 'Не удалось прочитать отчёт. Проверьте подключение и формат ответа CGI.'));
  }
}
