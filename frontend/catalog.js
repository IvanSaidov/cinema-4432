'use strict';

const byId = id => document.getElementById(id);
const money = new Intl.NumberFormat('ru-RU', {style: 'currency', currency: 'RUB', minimumFractionDigits: 0});
const dateAndTime = new Intl.DateTimeFormat('ru-RU', {
  day: 'numeric', month: 'long', hour: '2-digit', minute: '2-digit', timeZone: 'Europe/Moscow',
});
const timeOnly = new Intl.DateTimeFormat('ru-RU', {
  hour: '2-digit', minute: '2-digit', timeZone: 'Europe/Moscow',
});
const days = new Intl.DateTimeFormat('sv-SE', {
  year: 'numeric', month: '2-digit', day: '2-digit', timeZone: 'Europe/Moscow',
});
const tabLabel = new Intl.DateTimeFormat('ru-RU', {
  day: 'numeric', month: 'long', weekday: 'short', timeZone: 'Europe/Moscow',
});
const selections = new Set();
let date = '';
let sessions = [];
let session = null;
let hall = null;
let pending = false;
let notice = '';
let scheduleRequest = 0;
let hallRequest = 0;

function element(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function asList(data) {
  if (!Array.isArray(data)) throw new Error('CGI вернул данные в неожиданном формате.');
  return data;
}

function currentSchedule() {
  return sessions.filter(show => days.format(new Date(show.starts_at)) === date);
}

function renderDates(dates) {
  byId('dates').replaceChildren(...dates.map(day => {
    const label = tabLabel.format(new Date(day + 'T12:00:00+03:00'));
    const tab = element('button', '', label);
    tab.type = 'button';
    tab.dataset.day = day;
    tab.setAttribute('aria-pressed', day === date);
    return tab;
  }));
}

function sessionText(selected) {
  return selected.film.title + ' · ' + dateAndTime.format(new Date(selected.starts_at)) + ' · ' + selected.hall.name;
}

function renderSchedule() {
  const groups = new Map();
  for (const show of currentSchedule()) {
    if (!groups.has(show.film.id)) groups.set(show.film.id, []);
    groups.get(show.film.id).push(show);
  }

  const cards = [];
  for (const shows of groups.values()) {
    const film = shows[0].film;
    const card = element('article', 'film');
    const details = element('div', 'film-body');
    const buttons = element('div', 'sessions');
    buttons.setAttribute('role', 'group');
    buttons.setAttribute('aria-label', 'Сеансы фильма «' + film.title + '»');
    shows.sort((first, second) => Date.parse(first.starts_at) - Date.parse(second.starts_at));
    for (const show of shows) {
      const button = element('button');
      button.type = 'button';
      button.dataset.session = show.id;
      button.setAttribute('aria-pressed', show.id === session?.id);
      const past = Date.parse(show.starts_at) <= Date.now();
      button.disabled = pending || past || show.available_seats === 0;
      button.append(
        element('strong', '', timeOnly.format(new Date(show.starts_at))),
        element('span', 'room', show.hall.name),
        element('small', '', past ? 'Начался' : show.available_seats ? 'Свободно: ' + show.available_seats + ' · ' + money.format(show.seatPrice / 100) : 'Нет мест'),
      );
      buttons.append(button);
    }
    const header = element('div', 'movie-heading');
    header.append(element('h3', '', film.title));
    if (film.age_rating != null) header.append(element('span', 'age', film.age_rating + '+'));
    details.append(header, element('small', 'film-meta', [film.genre, film.duration_minutes && film.duration_minutes + ' мин'].filter(Boolean).join(' · ')), buttons);
    if (film.art === 'north' || film.art === 'night') {
      card.classList.add('illustrated');
      card.append(element('div', 'poster poster-' + film.art));
    }
    card.append(details);
    cards.push(card);
  }
  byId('films').replaceChildren(...cards);
}

function renderHall() {
  byId('hall').hidden = !hall;
  if (!hall) return;

  const map = byId('map');
  const columnCount = Math.max(1, ...hall.rows.map(row => row.seats.length));
  map.style.setProperty('--seat-columns', columnCount);
  map.replaceChildren(...hall.rows.map(row => {
    const line = element('div', 'row');
    const label = element('small', '', row.number);
    label.setAttribute('aria-hidden', 'true');
    line.append(label);
    for (const seat of row.seats) {
      const button = element('button', 'seat', seat.number);
      button.type = 'button';
      button.dataset.seat = seat.id;
      if (seat.vip) button.classList.add('vip');
      if (seat.status === 'occupied' || seat.status === 'held') button.classList.add(seat.status);
      const state = {occupied: 'занято', held: 'в резерве'}[seat.status] ?? money.format(hall.seat_price_kopecks / 100);
      button.setAttribute('aria-label', 'Ряд ' + row.number + ', место ' + seat.number + (seat.vip ? ', VIP, ' : ', ') + state);
      button.setAttribute('aria-pressed', selections.has(seat.id));
      button.disabled = pending || seat.status !== 'available';
      line.append(button);
    }
    return line;
  }));
}

function selectedPlaces() {
  return hall?.rows.flatMap(row =>
    row.seats.filter(seat => selections.has(seat.id)).map(seat => ({...seat, row: row.number}))
  ) ?? [];
}

function renderOrder() {
  const places = selectedPlaces();
  const unitPrice = session?.seatPrice ?? 0;
  byId('seat-count').hidden = !hall;
  byId('seat-count').textContent = places.length + ' из ' + maxSeats;
  byId('order-info').textContent = session ? sessionText(session) : 'Сначала выберите сеанс.';
  byId('items').replaceChildren(...places.map(place => {
    const item = element('li');
    item.append(element('span', '', seatLabel(place)),
      element('span', '', money.format(unitPrice / 100)));
    return item;
  }));
  byId('total').textContent = money.format(unitPrice * places.length / 100);
  byId('book').disabled = pending || !places.length || (role === 'cashier' && !selectedCustomer) || Date.parse(session?.starts_at) <= Date.now();
  byId('book').textContent = pending ? 'Бронируем…' : role === 'guest' ? 'Войти для бронирования' : role === 'cashier' ? 'Оформить заказ' : 'Забронировать';
  byId('status').classList.toggle('warning', Boolean(notice));
  byId('status').textContent = notice || (places.length === maxSeats ? limitNotice : '') || (hall && !places.length ? 'Выберите свободное место на схеме.' : '');
}

async function loadSchedule() {
  const version = ++scheduleRequest;
  byId('schedule-status').textContent = 'Загружаем расписание…';
  byId('reload-schedule').hidden = true;
  try {
    const [movieData, sessionData] = await Promise.all([requestApi('movies'), requestApi('sessions')]);
    if (version !== scheduleRequest) return;
    const catalog = new Map(asList(movieData).map(movie => [movie.id, movie]));
    sessions = asList(sessionData).map(show => {
      const seatPrice = Math.round(Number(show.base_price) * 100);
      if (!Number.isFinite(Date.parse(show.starts_at)) || !Number.isSafeInteger(seatPrice) || seatPrice < 0) {
        throw new Error('Некорректная дата или цена сеанса.');
      }
      return {
        id: show.id,
        film: catalog.get(show.film_id) ?? {id: show.film_id, title: show.film_title},
        hall: {id:show.hall_id, name: show.hall_name},
        starts_at: show.starts_at,
        available_seats: show.available_seats,
        seatPrice,
      };
    });
    const dates = [...new Set(sessions.map(show => days.format(new Date(show.starts_at))))].sort();
    const today = days.format(new Date());
    if (!dates.includes(date)) date = dates.find(day => day >= today) ?? dates.at(-1) ?? '';
    const film = sessions.find(show => show.film.art === 'north')?.film;
    byId('hero-title').textContent = film?.title ?? 'Киноцентр';
    byId('featured').textContent = film ? [film.genre, film.age_rating + '+'].join('  ·  ') : 'Афиша и билеты онлайн';
    renderDates(dates);
    renderSchedule();
    byId('schedule-status').textContent = dates.length ? '' : 'Сеансов пока нет.';
  } catch (error) {
    if (version !== scheduleRequest) return;
    byId('schedule-status').textContent = 'Не удалось загрузить каталог или расписание. ' + error.message;
    byId('reload-schedule').hidden = false;
  }
}

async function loadHall(selected) {
  const request = ++hallRequest;
  byId('session-label').textContent = 'Загружаем схему зала…';
  try {
    const data = await requestApi('seats', {session_id: selected.id});
    if (request !== hallRequest) return;
    const rows = new Map();
    for (const place of asList(data)) {
      const number = place.row_number;
      if (!rows.has(number)) rows.set(number, []);
      const status = place.status === 'available' ? 'available' : place.status === 'reserved' ? 'held' : 'occupied';
      rows.get(number).push({id: String(place.id), number: place.seat_number, vip: place.seat_type === "vip", status});
    }
    hall = {
      rows: [...rows].sort(([first], [second]) => first - second).map(([number, seats]) => ({
        number, seats: seats.sort((first, second) => first.number - second.number),
      })),
      seat_price_kopecks: selected.seatPrice,
    };
    const available = new Set(hall.rows.flatMap(row =>
      row.seats.filter(seat => seat.status === 'available').map(seat => seat.id)));
    for (const id of selections) if (!available.has(id)) selections.delete(id);
    selected.available_seats = available.size;
    const listed = sessions.find(show => show.id === selected.id);
    if (listed) listed.available_seats = available.size;
    renderSchedule();
    byId('session-label').textContent = hall.rows.length ? sessionText(selected) : 'Схема зала для этого сеанса пока пуста.';
  } catch (error) {
    if (request !== hallRequest) return;
    hall = null;
    byId('session-label').textContent = error.status === 404
      ? 'Сеанс недоступен. Выберите другой.'
      : 'Не удалось загрузить схему зала. Нажмите на сеанс, чтобы повторить.';
  }
  renderHall();
  renderOrder();
}

byId('dates').addEventListener('click', event => {
  const button = event.target.closest('[data-day]');
  if (!button || pending || date === button.dataset.day) return;
  date = button.dataset.day;
  clearSelection();
  for (const tab of byId('dates').querySelectorAll('[data-day]')) tab.setAttribute('aria-pressed', tab === button);
  renderSchedule();
});

byId('films').addEventListener('click', event => {
  const button = event.target.closest('[data-session]');
  if (!button || button.disabled || pending) return;
  const selected = currentSchedule().find(show => String(show.id) === button.dataset.session);
  if (!selected) return;
  if (session?.id !== selected.id) {
    session = selected;
    selections.clear();
    notice = '';
  }
  for (const item of byId('films').querySelectorAll('[data-session]')) {
    item.setAttribute('aria-pressed', item === button);
  }
  hall = null;
  renderHall();
  renderOrder();
  loadHall(session);
  byId('map-title').focus({preventScroll: true});
  byId('booking').scrollIntoView({block: 'start'});
});

byId('map').addEventListener('click', event => {
  const button = event.target.closest('[data-seat]');
  if (!button || button.disabled || pending) return;
  const id = button.dataset.seat;
  if (selections.has(id)) selections.delete(id);
  else if (selections.size >= maxSeats) {
    notice = limitNotice;
    renderOrder();
    return;
  } else selections.add(id);
  button.setAttribute('aria-pressed', selections.has(id));
  notice = '';
  renderOrder();
});
