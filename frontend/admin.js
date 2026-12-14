'use strict';

const sections = {films:'Фильмы', shows:'Сеансы', halls:'Залы', reports:'Отчёты'};
const singular = {films:'фильм', shows:'сеанс', halls:'зал'};

function describe(kind, item) {
  if (kind === 'films') return [item.title, [item.genre, item.duration_minutes + ' мин', item.age_rating + '+'].join(' · ')];
  if (kind === 'halls') return [item.name, item.rows + ' × ' + item.columns + ' · мест ' + item.rows * item.columns];
  const title = db.films.find(f => f.id === item.film_id).title;
  const room = db.halls.find(h => h.id === item.hall_id).name;
  return [title, dateAndTime.format(new Date(item.starts_at)) + ' МСК · ' + room + ' · ' + money.format(Number(item.base_price))];
}

function adminPage(key = 'films') {
  if (!Object.hasOwn(sections, key)) key = 'films';
  heading('Управление киноцентром', 'Изменения затрагивают только демонстрационный каталог этого браузера.');
  const tabs = element('div', 'actions');
  for (const [kind, title] of Object.entries(sections)) {
    tabs.append(link(title, '#admin/' + kind, kind === key ? 'action' : 'tab-link'));
  }
  page.append(tabs);
  if (key === 'reports') return reportPage();
  const toolbar = element('div', 'split');
  toolbar.append(element('h2', '', sections[key] + ' · ' + db[key].length),
    button('Добавить ' + singular[key], () => editRecord(key), 'primary'));
  page.append(toolbar);
  for (const item of db[key]) {
    const row = element('article', 'panel split');
    const info = element('div');
    const [title, text] = describe(key, item);
    info.append(element('h3', '', title), element('p', 'muted', text));
    const actions = element('div', 'actions');
    actions.append(button('Изменить', () => editRecord(key, item)),
      button('Удалить', async () => {
        if (!await confirmAction('Удалить ' + singular[key] + '?', title + ' · ' + text, 'Удалить')) return;
        const reason = blocked(key, item, null);
        if (reason) {
          row.querySelector('.warning')?.remove();
          row.append(element('p', 'warning', reason));
          return;
        }
        db[key] = db[key].filter(record => record.id !== item.id);
        saveState();
        route();
      }));
    row.append(info, actions);
    page.append(row);
  }
}

function blocked(kind, original, next) {
  if (!original) return '';
  if (kind === 'shows' && db.orders.some(o => o.show.id === original.id && ['reserved','paid'].includes(o.status))) {
    return 'У сеанса есть действующие заказы.';
  }
  const inUse = db.shows.some(s => s[kind === 'films' ? 'film_id' : 'hall_id'] === original.id);
  if (kind !== 'shows' && inUse && !next) return 'Сначала перенесите или удалите связанные сеансы.';
  if (kind === 'halls' && inUse && (original.rows !== next.rows || original.columns !== next.columns)) {
    return 'Изменить схему можно только у зала без сеансов.';
  }
  return '';
}

function overlap(shows, films) {
  const sorted = [...shows].sort((a,b) => Date.parse(a.starts_at) - Date.parse(b.starts_at));
  const until = new Map();
  for (const show of sorted) {
    const start = Date.parse(show.starts_at);
    if (until.get(show.hall_id) > start) return true;
    until.set(show.hall_id, start + films.find(f => f.id === show.film_id).duration_minutes * 60000);
  }
  return false;
}

function editRecord(kind, original) {
  page.replaceChildren();
  heading((original ? 'Изменить ' : 'Добавить ') + singular[kind]);
  const form = element('form', 'panel stack narrow');
  const error = element('p', 'warning');
  error.role = 'alert';
  function field(name, label, type, initial, attributes = {}) {
    const wrap = element('label', '', label);
    const select = Array.isArray(type);
    const input = element(select ? 'select' : 'input');
    if (select) {
      for (const [val, text] of type) input.add(new Option(text, val));
    } else {
      input.type = type;
      input.maxLength = 100;
    }
    input.name = name;
    input.required = true;
    Object.assign(input, attributes);
    const preset = original?.[name] ?? initial;
    if (preset != null) input.value = preset;
    wrap.append(input);
    form.append(wrap);
  }
  if (kind === 'films') {
    field('title','Название','text');
    field('genre','Жанр','text');
    field('duration_minutes','Продолжительность, мин','number',100,{min:1,max:1440});
    field('age_rating','Возраст',[0,6,12,16,18].map(n => [n,n + '+']),12);
  } else if (kind === 'halls') {
    field('name','Название зала','text');
    field('rows','Ряды','number',5,{min:1,max:50});
    field('columns','Мест в ряду','number',8,{min:1,max:60});
  } else {
    field('film_id','Фильм',db.films.map(f => [f.id,f.title]));
    field('hall_id','Зал',db.halls.map(h => [h.id,h.name]));
    field('time','Начало по Москве','datetime-local',original?.starts_at.slice(0,16));
    field('base_price','Цена билета, ₽','number',450,{min:0.01,max:999999,step:0.01});
    if (!db.films.length || !db.halls.length) error.textContent = 'Для сеанса нужны фильм и зал.';
  }
  const actions = element('div', 'actions');
  actions.append(element('button','primary','Сохранить'), button('Отмена',route));
  form.append(error, actions);
  page.append(form);
  form.querySelector('input, select').focus();
  form.onsubmit = event => {
    event.preventDefault();
    const item = {...original, id: original?.id ?? db.sequence + 1};
    for (const [key, val] of new FormData(form)) {
      if (!val.trim()) {
        error.textContent = 'Заполните все поля.';
        return;
      }
      if (key === 'time') item.starts_at = val + ':00+03:00';
      else if (key === 'base_price') item[key] = Number(val).toFixed(2);
      else item[key] = ['title','genre','name'].includes(key) ? val.trim() : Number(val);
    }
    if (kind === 'shows' && !(Date.parse(item.starts_at) > Date.now())) {
      error.textContent = 'Выберите время в будущем.';
      return;
    }
    const reason = blocked(kind, original, item);
    if (reason) {
      error.textContent = reason;
      return;
    }
    const next = original ? db[kind].map(row => row.id === original.id ? item : row) : [...db[kind], item];
    if (overlap(kind === 'shows' ? next : db.shows, kind === 'films' ? next : db.films)) {
      error.textContent = 'Сеансы в одном зале пересекаются по времени.';
      return;
    }
    db[kind] = next;
    if (!original) db.sequence++;
    saveState();
    route();
  };
}

function reportPage() {
  const paid = db.orders.filter(o => o.status === 'paid');
  const refunded = db.orders.flatMap(o => o.tickets).filter(t => t.status === 'cancelled');
  const current = orders => orders.flatMap(o => o.tickets).filter(t => t.status !== 'cancelled');
  const sum = list => list.reduce((acc,t) => acc + t.place.price, 0);
  const stats = element('div', 'tickets');
  const tickets = current(paid);
  stats.append(panel(rubles(sum(tickets)), 'Выручка за вычетом возвратов'),
    panel(tickets.length, 'Продано билетов'), panel(tickets.filter(t => t.status === 'used').length, 'Проходов'),
    panel(rubles(sum(refunded)), 'Возвращено'));
  page.append(stats, element('h2', '', 'По сеансам'), element('p','muted','Учитываются только заказы демонстрационного режима.'));
  for (const show of db.shows) {
    const [title, text] = describe('shows',show);
    const row = panel(title,text);
    const sold = paid.filter(o => o.show.id === show.id);
    row.append(element('strong', '', 'Билетов ' + current(sold).length + ' · ' + rubles(sum(current(sold)))));
    page.append(row);
  }
}
