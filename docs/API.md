# Cinema Backend — HTTP API

ЛР №3, группа 4432, вариант 20. Рабочий endpoint: `/cgi-bin/cinema.cgi`. Контракт для режима CGI, не для автономного `?demo=1`.

## 1. Протокол и безопасность

- GET: параметры в query string; POST: `Content-Type: application/x-www-form-urlencoded`, параметры в теле. `action` обязателен для всех прикладных операций. Максимальный размер тела/строки — 8192 байта.
- Ответ: `application/json; charset=UTF-8`, `Cache-Control: no-store`. При успехе `{"success":true,"action":"...","data":...}`. Каталог дополнительно возвращает `count`. `validate` — специальный учебный ответ.
- Все защищённые операции используют сессионную cookie `cinema_session`, устанавливаемую сервером при login: `HttpOnly`, `SameSite=Strict`, `Secure` на HTTPS, `Path=/cgi-bin/`, срок 8 часов. Токены и пароли не хранить в localStorage/sessionStorage. Роль и идентификатор действующего пользователя определяются сервером, а не формой.
- Для защищённых POST требуется точное совпадение заголовка Origin с `CINEMA_ORIGIN` Apache. Стенд: `https://cinema-pm.tail9b94f9.ts.net:8443`. Все операции на одном origin; прямого доступа браузера к PostgreSQL нет.
- Денежные значения в заказах, билетах, оплате, возврате и сводке отчёта — целые копейки. Исключения: `sessions.base_price` — десятичная строка в рублях, `base_price` в административных запросах — десятичное значение в рублях. UUID заказа, билета и попытки оплаты передаются строкой; ID каталога/пользователя — положительные целые. ID платежа и возврата в checkout-ответах — строки.
- Время: ISO 8601 с часовым поясом (UTC либо явное смещение); допускается дробная часть секунд до 6 знаков при создании/изменении сеанса в подготовленном backend. Для отчёта даты включительно по Москве. Таймер резерва рассчитывается по `expires_at` сервера.

## 2. Состояние интеграции

В опубликованном backend имеются CGI-обработчики всех действий из таблиц ниже. `orders`, `delete_film`, `delete_session`, `find_customer` и новая реализация `reports` требуют новых SQL-функций DBA, которые ещё не подтверждены на стенде. Существующий развёрнутый CGI и финальный собранный бинарник могут различаться. Установка финального бинарника допускается после миграций, preflight и тестов. Прикладная оплата и возврат — серверная учебная симуляция, не реальный эквайринг.

## 3. Операции

| Метод | Action | Параметры кроме action | Прикладная роль | `data` |
|---|---|---|---|---|
| GET | movies | — | любой | массив фильмов |
| GET | sessions | — | любой | массив сеансов |
| GET | seats | session_id | любой | массив мест |
| GET/POST | validate | session_id, seat_id | любой | проверенные параметры; не бронь |
| POST | register | email, password, name | гость (публичная операция) | `{id,name,role}`, 201; без входа |
| POST | login | email, password | любой | `{id,name,role}`, Set-Cookie |
| GET | me | — | авторизованный | `{id,name,role}` |
| POST | logout | — | любой | `{logged_out:true}`, очистка cookie |
| POST | reserve | session_id, seat_ids (через запятую), customer_id (только кассир) | customer, cashier | резерв, 201 |
| GET | order | order_id | владелец, cashier, admin | актуальный заказ |
| GET | orders | — | customer, cashier | массив заказов |
| POST | pay | order_id, attempt_id | customer, cashier | результат платежа и билеты |
| POST | cancel | order_id | customer, cashier | `{id,status:"cancelled"}` |
| POST | refund | ticket_id | customer, cashier | результат возврата |
| POST | compensate_payment | order_id, attempt_id | cashier | результат компенсации unapplied |
| POST | validate_ticket | ticket_id, session_id | controller | погашенный билет и сведения о месте |
| GET | find_customer | email | cashier | `{id,name,email}` или 404 |
| GET | halls | — | admin | `[{id,name}, ...]` |
| GET | hall_seats | hall_id | admin | `[{id,hall_id,row_number,seat_number}, ...]` |
| POST | save_film | id (необязательно), title, genre, duration_minutes, age_rating | admin | `{id}` |
| POST | delete_film | film_id | admin | `{id}` |
| POST | save_hall | id (необязательно), name | admin | `{id}` |
| POST | add_seat | hall_id, row_number, seat_number | admin | `{id}` |
| POST | create_session | film_id, hall_id, starts_at, base_price | admin | `{id}` |
| POST | move_session | session_id, starts_at, base_price | admin | `{id}` |
| POST | delete_session | session_id | admin | `{id}` |
| GET | reports | date_from, date_to, hall_id (необязательно) | admin | `{summary:{...}}` |

Не передавать пустые необязательные параметры `id`, `hall_id`, `customer_id`: их отсутствие и пустая строка различаются. Для кассира при оформлении от имени клиента передавать найденный ID покупателя. Доступ проверяется повторно в SQL-функциях; недоступный заказ не раскрывается по UUID. Регистрируемые пользователи имеют только роль customer. Пароль 8–1024 байт UTF-8; email до 254 байт, имя до 200 байт.

## 4. Каталог

Примеры `data`:

```json
[{"id":1,"title":"Интерстеллар","genre":"Фантастика","duration_minutes":169,"age_rating":12}]
```

```json
[{"id":1,"film_id":1,"film_title":"Интерстеллар","hall_id":1,"hall_name":"Зал №1","starts_at":"2027-01-01T18:00:00Z","base_price":"550.00","available_seats":10,"total_seats":12}]
```

```json
[{"id":4,"row_number":1,"seat_number":4,"status":"available"}]
```

Статусы места: `available`, `reserved`, `sold`. Просроченный резерв отображается как свободный. Пустая схема существующего сеанса — пустой массив, неизвестный сеанс — 404. `validate` проверяет формат двух положительных чисел и не создаёт заказ.

## 5. Резерв и история заказов

`POST action=reserve&session_id=1&seat_ids=4,5` — одна атомарная транзакция, 201. При конфликте хотя бы одного места отклоняется вся заявка. Резерв не дольше 15 минут и не позже начала сеанса. Сумма определяется сервером.

```json
{"id":"41d9deae-1261-42b0-872a-7f9622799df4","session_id":1,"status":"reserved","total_amount":110000,"created_at":"2026-12-14T18:00:00Z","expires_at":"2026-12-14T18:15:00Z","items":[{"seat_id":4,"price":55000},{"seat_id":5,"price":55000}]}
```

`GET order` возвращает объект в следующем формате (пример оплаченного заказа из одного билета):

```json
{
  "id":"41d9deae-1261-42b0-872a-7f9622799df4",
  "customer_id":1,"session_id":1,"status":"paid","total_amount":55000,
  "created_at":"2026-12-14T18:00:00+00:00","expires_at":"2026-12-14T18:15:00+00:00",
  "paid_payment_id":5,
  "items":[{"seat_id":4,"price":55000,"status":"sold"}],
  "tickets":[{"id":"a9f82d99-c746-4cc7-98dc-8d3e2acc7ea1","order_id":"41d9deae-1261-42b0-872a-7f9622799df4","session_id":1,"seat_id":4,"price":55000,"status":"issued","issued_at":"2026-12-14T18:02:21+00:00","used_at":null,"refund_pending":false}]
}
```

`GET orders` возвращает массив таких же объектов (пустой массив при отсутствии заказов), от новых к старым; покупатель видит свои, кассир все. Список загружается с сервера после авторизации и при открытии истории; после logout локальный список очищается. Для отображения ряда/номера в позициях использовать каталог `seats`. Отсутствие `row_number` в позиции само по себе не ошибка. Статусы заказа: `reserved`, `paid`, `cancelled`, `expired`, `partially_refunded`, `refunded`. Статусы позиций: `held`, `sold`, `released`. Статусы билета: `issued`, `used`, `cancelled`.

## 6. Платёж и возврат

`pay`: `attempt_id` — UUID, сохраняется при повторе того же запроса после обрыва связи. Новый UUID создаётся после явного отказа. Клиент не передаёт сумму, статус или признак успешности оплаты. `data` содержит:

```json
{"order_id":"41d9deae-1261-42b0-872a-7f9622799df4","order_status":"paid","payment":{"id":"5","status":"succeeded","amount":55000,"paid_at":"2026-12-14T18:02:21+00:00","compensation_status":null},"tickets":[{"id":"a9f82d99-c746-4cc7-98dc-8d3e2acc7ea1","order_id":"41d9deae-1261-42b0-872a-7f9622799df4","session_id":1,"seat_id":4,"price":55000,"status":"issued","issued_at":"2026-12-14T18:02:21+00:00","used_at":null,"refund_pending":false}]}
```

`payment.status`: `succeeded` (выпуск билетов), `failed` (действующий резерв сохраняется, `tickets:[]`), `unapplied` (подтверждённое, но неприменённое списание, `tickets:[]`, требуется компенсация). `success:true` — запрос обработан, не гарантирует успех платежа. Повтор с тем же ключом не создаёт новые платежи и билеты. Если после первоначального ответа заказ уже изменился (возврат/погашение), ответ повторной оплаты содержит актуальные состояния; UI должен обновить заказ через `order`, а не ожидать неизменный снимок. В учебной среде отказ моделируется переменной `CINEMA_DEMO_PAYMENT_RESULT=failed` на стороне процесса CGI; не включать этот режим на общем стенде для всех пользователей. `compensate_payment` доступна кассиру по исходному `order_id` и `attempt_id`. Реального списания средств нет.

`cancel`: `{id,status:"cancelled"}`, освобождает все места неоплаченного резерва. `refund`: пример `data`:

```json
{"refund_id":"7","ticket_id":"a9f82d99-c746-4cc7-98dc-8d3e2acc7ea1","order_id":"41d9deae-1261-42b0-872a-7f9622799df4","payment_id":"5","amount":55000,"status":"succeeded","ticket_status":"cancelled","order_status":"refunded","refunded_at":"2026-12-14T18:03:21+00:00"}
```

При возврате части билетов статус `partially_refunded`; последнего — `refunded`. Возвращённое место освобождается. Использованный билет возврату не подлежит. Новая заявка после начала сеанса запрещена. Компенсация неприменённой оплаты отличается от возврата билета: `ticket_id` может быть NULL.

## 7. Контроль прохода

`POST validate_ticket` принимает UUID билета и ID выбранного сеанса; успешный запрос одновременно погашает билет. QR-код содержит только UUID. Успешный `data`:

```json
{"id":"a9f82d99-c746-4cc7-98dc-8d3e2acc7ea1","order_id":"41d9deae-1261-42b0-872a-7f9622799df4","session_id":1,"seat_id":4,"price":55000,"status":"used","issued_at":"2026-12-14T18:02:21Z","used_at":"2026-12-14T18:04:21Z","row_number":1,"seat_number":4,"hall_name":"Зал №1","film_title":"Интерстеллар"}
```

UI показывает фильм, зал, ряд, место; идентификаторы сохраняются для проверки соответствия запроса. Для уже использованного, аннулированного, ожидающего возврата или относящегося к другому сеансу билета проход запрещён. Текущее SQL-правило не задаёт отдельное временное окно допуска; не заявлять его реализацию.

## 8. Административные операции

`save_*` без `id` создаёт объект, с `id` обновляет. `duration_minutes` положительное целое, `age_rating` из 0/6/12/16/18. `base_price` положительная десятичная строка (до двух знаков после точки). `starts_at` — например `2026-12-17T18:00:00+03:00` или `2026-12-17T15:00:00.000Z`. Пересекающиеся сеансы одного зала запрещены. Схема зала заполняется до создания сеанса; изменение существующей схемы регулируется ограничениями DBA. Сеанс с заказами/начавшийся сеанс нельзя переносить или удалять. Физическое удаление фильма не должно разрушать историю заказов; запрет или архивирование согласуется с DBA. Новый контракт `delete_film`/`delete_session` предполагает возвращаемый ID и 409 `OBJECT_IN_USE` при запрещённом удалении.

## 9. Отчётность (целевой SQL-контракт)

`GET reports&date_from=2026-12-01&date_to=2026-12-31`, необязательный `hall_id`. `data.summary`:

```json
{"session_count":2,"capacity":24,"sold_seats":1,"reserved_seats":0,"sales_amount":110000,"refund_amount":55000,"net_revenue":55000,"occupancy_percent":4.17}
```

Суммы — копейки; `net_revenue = sales_amount - refund_amount` (может быть отрицательным); `sold_seats + reserved_seats <= capacity`; процент 0–100, при нулевой вместимости 0. Продажи по дате применённой оплаты, возвраты по дате подтверждённого возврата билета, вместимость/занятость по дате сеанса; обе даты периода включены по Москве. Компенсации unapplied не входят в продажи/возвраты билетов. Финальный обработчик ожидает `cinema.get_reports` с этим форматом. Прежняя версия считала все показатели по дате сеанса; подмены новой семантики старой в финальном CGI нет. Дополнительные поля допустимы, обязательная сводка сохраняется.

## 10. Ошибки

```json
{"success":false,"code":"TICKET_CANCELLED","error":"Ticket cancelled"}
```

| HTTP | Коды (основные) |
|---|---|
| 400 | INVALID_PARAMETER, DUPLICATE_SEAT |
| 401 | UNAUTHORIZED, INVALID_CREDENTIALS |
| 403 | FORBIDDEN (в т.ч. Origin/роль) |
| 404 | ORDER_NOT_FOUND, SESSION_NOT_FOUND, SEAT_NOT_FOUND, TICKET_NOT_FOUND, CUSTOMER_NOT_FOUND, OBJECT_NOT_FOUND, PAYMENT_NOT_FOUND, UNKNOWN_ACTION |
| 405 | METHOD_NOT_ALLOWED |
| 409 | SEAT_UNAVAILABLE, SESSION_ALREADY_STARTED, RESERVATION_EXPIRED, ORDER_CANCELLED, ORDER_ALREADY_PAID, PAYMENT_CONFLICT, TICKET_ALREADY_USED, TICKET_CANCELLED, TICKET_SESSION_MISMATCH, REFUND_PENDING, REFUND_FAILED, EMAIL_ALREADY_EXISTS, SESSION_OVERLAP, DUPLICATE_OBJECT, OBJECT_IN_USE, INVALID_STATE |
| 413/414/415 | превышение лимита тела/URL, неподдерживаемый Content-Type |
| 500 | INTERNAL_ERROR |

Старые каталожные ошибки и ошибки разбора запроса могут содержать только `success` и `error` без `code`. Frontend показывает локализованное сообщение, а не англоязычный технический текст. `403` не означает аннулирование билета; `TICKET_CANCELLED` — 409.

## 11. Проверка

`cmake --build backend/build -j2` и `ctest --test-dir backend/build --output-on-failure` проверяют модульные тесты. `python3 backend/tests/integration/cgi_smoke.py` проверяет HTTP без бизнес-мутаций, а `--write` создаёт отдельные тестовые данные IT-* и проверяет полный цикл. Для отсутствующих миграций используйте `--legacy`; результат со SKIP не является полной приёмкой. См. `INTEGRATION_HANDOFF_RU.md`.

## Дополнение по сверке с ЛР №1–2 (имеет приоритет)
- `reserve`: 1–10 мест; 11 и более — HTTP 400 `INVALID_PARAMETER`.
- `seats` и `hall_seats`: дополнительное поле `seat_type` (`standard`/`vip`); цена пока едина. До миграции чтение возвращает `standard`; это временная совместимость.
- `add_seat`: необязательный `seat_type`, по умолчанию standard (сохраняется старый SQL-вызов); явный тип вызывает новую перегрузку.
- POST admin: `update_seat(seat_id,row_number,seat_number,seat_type)`, `delete_seat(seat_id)`, `delete_hall(hall_id)`. Ответ `data.id`; 409 `OBJECT_IN_USE` при конфликте, 404 `OBJECT_NOT_FOUND`, 403 `FORBIDDEN`.
- `CINEMA_MAINTENANCE_MODE=1` на сервере: бизнес-POST возвращают 503 `MAINTENANCE_MODE`, чтение, login/logout и учебная проверка `validate` доступны. Технические записи сессий и фоновые задачи не блокируются.
- Платёжный порт `IPaymentGateway` и `DemoPaymentGateway` выделены из checkout. Это синхронная симуляция, не банковский эквайринг. SQL и HTTP checkout сохраняют старый контракт.
