'use strict';

const sections = {films:'Фильмы', shows:'Сеансы', halls:'Залы', reports:'Отчёты'};
const singular = {films:'фильм', shows:'сеанс', halls:'зал'};

function describe(kind, item) {
  if (kind === 'films') return [item.title, [item.genre, item.duration_minutes + ' мин', item.age_rating + '+'].join(' · ')];
  if (kind === 'halls') return [item.name, demoMode ? 'Мест в зале · ' + roomSeats(item).length : 'Зал № ' + item.id];
  const title = db.films.find(f => f.id === item.film_id)?.title ?? item.film_title;
  const room = db.halls.find(h => h.id === item.hall_id)?.name ?? item.hall_name;
  return [title, dateAndTime.format(new Date(item.starts_at)) + ' МСК · ' + room + ' · ' + money.format(Number(item.base_price))];
}

let adminVersion = 0;
async function adminPage(key = 'films') {
  const request = ++adminVersion;
  if (!Object.hasOwn(sections, key)) key = 'films';
  if (key === 'reports') {
    heading('Отчёты', 'Продажи, возвраты и заполняемость залов за выбранный период');
    return reportPage();
  }
  heading('Управление киноцентром', demoMode ? 'Изменения сохраняются в демоверсии этого браузера.' : 'Каталог, расписание и схемы залов');
  const hash = location.hash;
  const identity = identityVersion;
  const stale = () => identity !== identityVersion || request !== adminVersion || hash !== location.hash;
  if (!demoMode) {
    const loading = element('p','muted','Обновляем каталог…');
    page.append(loading);
    try {
      const [films, halls, shows] = await Promise.all(['movies','halls','sessions'].map(action => requestApi(action)));
      if (stale()) return;
      Object.assign(db, {films:asList(films), halls:asList(halls), shows:asList(shows)});
      loading.remove();
    } catch (e) {
      if (stale()) return;
      loading.className = 'warning';
      loading.textContent = e.status ? e.message : 'Не удалось обновить каталог.';
      page.append(button('Обновить',route));
      return;
    }
  }
  const tabs = element('div', 'actions');
  for (const [kind, title] of Object.entries(sections)) {
    if (kind === 'reports') continue;
    tabs.append(link(title, '#admin/' + kind, kind === key ? 'action' : 'tab-link'));
  }
  page.append(tabs);
  const hallId = Number(hash.split('/')[2]);
  if (key === 'halls' && hallId) {
    const room = db.halls.find(h => h.id === hallId);
    if (!room) return page.append(panel('Зал не найден'));
    return editSeats(room, stale);
  }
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
    if (key === 'halls') actions.append(link('Схема мест', '#admin/halls/' + item.id, 'tab-link'));
    actions.append(button(key === 'shows' ? 'Перенести' : 'Изменить', () => editRecord(key, item)),
      button('Удалить', async () => {
        if (!await confirmAction('Удалить ' + singular[key] + '?', title + ' · ' + text, 'Удалить')) return;
        if (!row.isConnected) return;
        if (!demoMode) {
          const type = {films:'film',shows:'session',halls:'hall'}[key];
          return mutate(row, 'delete_' + type, {[type + '_id']:item.id}, item.id);
        }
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
  if (kind === 'shows' && (Date.parse(original.starts_at) <= Date.now() || db.orders.some(o => o.show.id === original.id))) {
    return 'Сеанс уже начался или у него есть история заказов.';
  }
  const inUse = db.shows.some(s => s[kind === 'films' ? 'film_id' : 'hall_id'] === original.id);
  if (kind !== 'shows' && inUse && !next) return 'Сначала перенесите или удалите связанные сеансы.';
  if (kind === 'halls' && !next && roomSeats(original).length) return 'Сначала удалите места из зала.';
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
    if (!original) form.append(element('p','muted','После сохранения откройте «Схема мест» и добавьте места до создания сеанса.'));
  } else {
    field('film_id','Фильм',db.films.map(f => [f.id,f.title]), null, {disabled:Boolean(original)});
    field('hall_id','Зал',db.halls.map(h => [h.id,h.name]), null, {disabled:Boolean(original)});
    field('time','Начало по Москве','datetime-local',original && new Date(Date.parse(original.starts_at) + 10800000).toISOString().slice(0,16));
    field('base_price','Цена билета, ₽','number',450,{min:0.01,max:99999999.99,step:0.01});
    if (!db.films.length || !db.halls.length) error.textContent = 'Для сеанса нужны фильм и зал.';
  }
  const actions = element('div', 'actions');
  actions.append(element('button','primary','Сохранить'), button('Отмена',route));
  if (kind === 'shows' && (!db.films.length || !db.halls.length)) actions.querySelector('.primary').disabled = true;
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
    if (!demoMode) {
      const fields = Object.fromEntries([...new FormData(form)].map(([key,val]) => [key, val.trim()]));
      if (kind === 'shows') {
        delete fields.time;
        fields.starts_at = item.starts_at;
        fields.base_price = item.base_price;
        if (original) fields.session_id = original.id;
        return mutate(form, original ? 'move_session' : 'create_session', fields, original?.id);
      }
      if (original) fields.id = original.id;
      return mutate(form, kind === 'films' ? 'save_film' : 'save_hall', fields, original?.id);
    }
    if (kind === 'halls' && !original) item.seats = [];
    if (kind === 'shows' && (!item.film_id || !item.hall_id)) {
      error.textContent = 'Для сеанса нужны фильм и зал.';
      return;
    }
    if (kind === 'shows' && !roomSeats(db.halls.find(h => h.id === item.hall_id)).length) {
      error.textContent = 'Сначала добавьте места в зал.';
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

// Do not change any catalog data until the server confirms the operation.
async function mutate(container, action, fields, expected) {
  if (!container.isConnected || container.ariaBusy === 'true') return;
  container.ariaBusy = 'true';
  const controls = [...container.querySelectorAll('button,input,select')].filter(n => !n.disabled);
  for (const n of controls) n.disabled = true;
  let error = container.querySelector('.warning');
  if (!error) {
    error = element('p','warning');
    error.role = 'alert';
    container.append(error);
  }
  error.textContent = '';
  try {
    const result = await requestApi(action,fields,'POST');
    requireResult(Number.isSafeInteger(result?.id) && result.id > 0 && (!expected || result.id === expected));
    if (container.isConnected) route();
  } catch (e) {
    error.textContent = e.status ? e.message : 'Сервер не подтвердил изменение. Обновите список перед повтором.';
  } finally {
    container.ariaBusy = 'false';
    for (const n of controls) n.disabled = false;
  }
}

async function editSeats(room, stale) {
  const top = element('div','split');
  top.append(element('h2','',room.name), link('← Все залы','#admin/halls','tab-link'));
  page.append(top);
  let seats;
  try {
    seats = demoMode ? roomSeats(room) : asList(await requestApi('hall_seats',{hall_id:room.id}));
    if (stale()) return;
    requireResult(seats.every(s => s.hall_id === room.id && Number.isSafeInteger(s.id)));
  } catch (e) {
    if (!stale()) page.append(panel('Схема недоступна',e.status ? e.message : 'Проверьте соединение.'),button('Повторить',route));
    return;
  }
  const layout = element('div','columns');
  const preview = panel('Схема зала', 'Выберите место на схеме для изменения или удаления.');
  const vip = seats.filter(s => s.seat_type === 'vip').length;
  preview.append(element('p','seat-stats','Всего мест · ' + seats.length + '     /     VIP · ' + vip));
  const map = element('div','map room-plan');
  const editor = element('div');
  preview.append(element('div','screen','Экран'), map);
  if (!seats.length) map.append(element('p','muted','В этом зале пока нет мест.'));
  const groups = new Map();
  for (const seat of [...seats].sort((a,b) => a.row_number-b.row_number || a.seat_number-b.seat_number)) {
    if (!groups.has(seat.row_number)) groups.set(seat.row_number, []);
    groups.get(seat.row_number).push(seat);
  }
  map.style.setProperty('--seat-columns',Math.max(1,...[...groups.values()].map(row => row.length)));
  for (const [number, row] of groups) {
    const line = element('div','row');
    line.append(element('small','',number));
    for (const seat of row) {
      const vip = seat.seat_type === 'vip';
      const node = button(seat.seat_number, () => edit(seat), vip ? 'seat vip' : 'seat');
      node.dataset.place = seat.id;
      node.setAttribute('aria-label', seatLabel({row:number,number:seat.seat_number,vip}));
      line.append(node);
    }
    map.append(line);
  }
  preview.append(element('p','muted seat-help','Золотая полоса обозначает VIP. Все места продаются по цене сеанса.'));
  layout.append(preview,editor);
  page.append(layout);
  function edit(original) {
    if (editor.ariaBusy === 'true') return;
    for (const node of map.querySelectorAll('button')) node.setAttribute('aria-pressed', Number(node.dataset.place) === original?.id);
    const form = element('form','panel stack seat-editor');
    form.append(element('h3','',original ? 'Изменить место' : 'Добавить место'));
    const lastRow = Math.max(1,...groups.keys());
    for (const [name,text,initial] of [['row_number','Ряд',lastRow],
      ['seat_number','Место',1 + Math.max(0,...(groups.get(lastRow) || []).map(s => s.seat_number))],
      ['seat_type','Категория','standard']]) {
      const label = element('label','',text);
      const input = element(name === 'seat_type' ? 'select' : 'input');
      input.name = name;
      input.required = true;
      if (name === 'seat_type') {
        input.add(new Option('Обычное','standard'));
        input.add(new Option('VIP','vip'));
      }
      else { input.type = 'number'; input.min = 1; input.max = 2147483647; }
      input.value = original?.[name] ?? initial;
      label.append(input);
      form.append(label);
    }
    const error = element('p','warning');
    error.role = 'alert';
    form.append(error,element('button','primary',original ? 'Сохранить' : 'Добавить место'));
    if (original) form.append(button('Новое место', () => edit()), button('Удалить место', async () => {
      if (await confirmAction('Удалить место?',room.name + ' · ряд ' + original.row_number + ', место ' + original.seat_number,'Удалить') &&
          form.isConnected) save(true);
    },'danger'));
    form.onsubmit = event => {event.preventDefault(); save(false);};
    function save(remove) {
      const fields = remove ? {} : Object.fromEntries(new FormData(form));
      if (original) fields.seat_id = original.id;
      else fields.hall_id = room.id;
      if (!demoMode) return mutate(editor,remove ? 'delete_seat' : original ? 'update_seat' : 'add_seat',fields,original?.id);
      if (db.shows.some(s => s.hall_id === room.id)) { error.textContent = messages.OBJECT_IN_USE; return; }
      const row = Number(fields.row_number), number = Number(fields.seat_number);
      if (!remove && seats.some(s => s !== original && s.row_number === row && s.seat_number === number)) {
        error.textContent = messages.DUPLICATE_OBJECT;
        return;
      }
      room.seats = seats.filter(s => s !== original);
      if (!remove) room.seats.push({id:original?.id ?? ++db.sequence,hall_id:room.id,row_number:row,seat_number:number,seat_type:fields.seat_type});
      saveState();
      route();
    }
    editor.replaceChildren(form);
  }
  edit();
}
