# Cinema Backend — PostgreSQL contract

ЛР №3, группа 4432, вариант 20. Backend C++17 + libpq; PostgreSQL 17.12. Источник реализованного SQL-контракта до миграции 006 — `database/README.md` и миграции ветки `feature/database`. Ниже согласуемые интерфейсы backend; новые функции 007+ пока требуют подтверждения DBA.

## 1. Разделение ответственности

- `cinema_dev` — действующая схема каталога: `films`, `halls`, `seats`, `sessions`, `session_seats`. Это не временная схема в финальной версии.
- `cinema` — `users`, `auth_sessions`, `orders`, `order_items`, `payments`, `tickets`, `refunds` и защищённые функции. PostgreSQL хранит авторитетное состояние, выполняет транзакции и ограничения; C++ проверяет HTTP-ввод, управляет сессией, передаёт проверенный actor и преобразует ответы в HTTP JSON.
- `cinema_db_admin` — владелец, применяет миграции; `cinema_app` — прикладная роль, SELECT каталога и EXECUTE согласованных функций. Не выдавать прямой SELECT таблиц пользователей/сессий или запись бизнес-таблиц. `PUBLIC` без CONNECT к базе. Внешние соединения БД не требуются; CGI использует `service=cinema` из `/etc/cinema/pg_service.conf`, `dbname=cinema`, `user=cinema_app`, `127.0.0.1`. Секреты вне Git.
- Все параметры SQL передаются через `PQexecParams`; SQLSTATE читается через `PQresultErrorField`. Прикладной actor получается только из серверной сессии, не из тела запроса.

## 2. Контракт 001–006 (реализован в опубликованной БД)

Имена функций схемы `cinema`, типы PostgreSQL:

| Функция | Результат |
|---|---|
| `auth_record(text)` | table(id, password_hash, role, display_name) |
| `register_customer(text,text,text)` | integer; email, Argon2id-хеш, имя |
| `create_auth_session(integer,text)` | table(session_id uuid, expires_at timestamptz) |
| `get_auth_session(text)` | table(user_id, role, display_name, session_id, expires_at) |
| `revoke_auth_session(text)` | boolean |
| `reserve_booking(integer,integer,integer[],integer,integer)` | jsonb, actor, session, seats, seconds, customer; цены в копейках |
| `get_order(integer,uuid)` | jsonb или SQL NULL; см. формат ниже |
| `cancel_order(integer,uuid)` | text |
| `expire_reservations(integer,integer)` | integer; служебная очистка |
| `record_payment(uuid,text,text,numeric,boolean)` | table(payment_id bigint, payment_status text); сумма в рублях |
| `get_payment(integer,text,text)` | table(payment_id,order_id,provider,external_id,amount_minor,currency,payment_status,recorded_at,compensation_status) |
| `get_ticket_refund_context(integer,uuid)` | table(ticket_id,order_id,payment_id,session_id,amount_minor,currency,eligibility) |
| `begin_refund(integer,bigint,uuid,text)` | bigint; NULL ticket для компенсации |
| `get_refund_request(integer,bigint)` | table(id,provider,request_id,payment_external_id,amount,currency,status) |
| `settle_refund(bigint,boolean)` | text |
| `get_refund_result(integer,bigint)` | table(refund_id,ticket_id,order_id,payment_id,amount_minor,currency,refund_status,order_status,ticket_status,recorded_at,settled_at) |
| `redeem_ticket_details(integer,uuid,integer)` | jsonb; actor, ticket, session; цена в копейках |
| `save_film(integer,integer,text,text,integer,integer)` | integer |
| `save_hall(integer,integer,text)` | integer |
| `add_seat(integer,integer,integer,integer)` | integer |
| `create_session(integer,integer,integer,timestamptz,numeric)` | integer; цена в рублях |
| `move_session(integer,integer,timestamptz,numeric)` | integer |
| `session_sales(integer,integer)` | table(capacity,reserved,sold,collected,refunded); суммы в рублях, по сеансу |

`get_order` включает `id`, `customer_id`, `session_id`, `status`, `total_amount` (руб.), `total_amount_minor` (коп.), `currency`, `created_at`, `expires_at`, `paid_payment_id`, `items`. Позиция включает `seat_id`, `price` (руб.), `price_minor` (коп.), `status`, `ticket_id`, `ticket_status`, `issued_at`, `used_at`, `voided_at`, `refund_pending` и другие документированные поля. До оплаты билет и `paid_payment_id` NULL. `serializeStoredOrder` использует `total_amount_minor` и `price_minor`, формирует отдельный массив `tickets` и не передаёт хеши или токены. Для `get_order` текущий PostgreSQL-адаптер также преобразует рублёвые поля в копейки; для `list_orders` требуется наличие готовых целочисленных `_minor` полей.

## 3. Новые функции — целевой контракт для DBA (не проверен)

| Сигнатура | Требование |
|---|---|
| `list_orders(actor_id integer) → jsonb` | Массив элементов `get_order` со всеми `_minor` полями и актуальными статусами, новые первыми; customer только свои, cashier все, остальные 42501. Пустой массив, не NULL. |
| `delete_film(actor_id integer, film_id integer) → integer` | Только admin; возвращает ID; не разрушает исторические заказы/сеансы. Если физическое удаление недопустимо — отказ. |
| `delete_session(actor_id integer, session_id integer) → integer` | Только admin; неначавшийся сеанс без заказов, возвращает ID; проверка и удаление атомарны с бронированием. |
| `find_customer(actor_id integer, email text) → jsonb` | Только cashier; точный нормализованный email, только активный customer; `{id,name,email}` либо SQL NULL/JSON null. |
| `get_reports(actor_id integer, date_from date, date_to date, hall_id integer) → jsonb` | Только admin; hall_id NULL = все. `{"summary":{"session_count":...,"capacity":...,"sold_seats":...,"reserved_seats":...,"sales_amount":...,"refund_amount":...,"net_revenue":...,"occupancy_percent":...}}`; деньги целые копейки. |

Все новые функции с проверкой actor, SECURITY DEFINER и безопасным фиксированным search_path; отозвать PUBLIC EXECUTE, выдать EXECUTE `cinema_app`. Не расширять прямые права на бизнес-таблицы. Не менять существующие сигнатуры и возвращаемые типы без согласования. Удаление недоступного объекта: P0002; нарушение состояния/связей: P0001 или 23503; отсутствие покупателя: NULL, не P0002. Разграничение ролей: 42501.

Для `get_reports`: период по Москве, обе даты включены; применённые оплаты по дате оплаты, подтверждённые возвраты билетов по дате возврата, заполняемость по дате сеанса. Суммы копейки (SQL `bigint` для значений), `net_revenue = sales_amount - refund_amount`, процент 0–100, при нулевой вместимости 0; компенсации unapplied не входят в выручку. Не соединять платежи и возвраты так, чтобы умножать суммы при нескольких позициях; проверять возврат в другом периоде. Финальный CGI не использует старый `session_sales` для периодной сводки. Согласовать изменение контракта до применения миграций.

## 4. Инварианты и SQLSTATE

- Один заказ — один сеанс, одна или несколько позиций. Цена фиксируется при резерве, сумма равна сумме позиций. Бронь атомарна; блокировки предотвращают двойную продажу. Не дольше 900 секунд и не позже начала сеанса. Просроченное состояние виртуально отображается как expired/available, физическая очистка — бизнес-функциями SQL.
- Один ключ `(provider, external_id)` идентифицирует попытку платежа. Повтор не создаёт новые билеты/списание. Failed сохраняет активный резерв. Успешный применённый платёж выпускает один билет на позицию. Late/unapplied требует компенсации. Доверенный CGI симулирует ответ провайдера; в браузере признака успешности нет.
- Возврат и погашение взаимоисключаются. Частичный возврат — `partially_refunded`, полный — `refunded`. Аннулированный билет не допускается, место освобождается. Использованное место остаётся sold. Новая заявка на возврат после начала сеанса запрещена.
- `CB001`–`CB008`: валидация и конфликты бронирования по порядку из `database/README.md`; `CP001`: конфликт ключа платежа; `CR001`: новая заявка после начала; `CT001`–`CT006`: некорректный/неизвестный/использованный/аннулированный/ожидающий возврата/чужой сеанс. `42501` запрет, `P0002` не найдено, `P0001` конфликт состояния, `23503` FK, `23505` уникальность, `23514` CHECK, `23P01` пересечение. CGI переводит SQLSTATE в структурированные HTTP-ошибки; не раскрывает SQL/секреты клиенту.

## 5. Миграции и проверка

Новая база: `database/bootstrap.sql`, `database/migrate.sql`, seed только для отдельного пустого учебного стенда; роли и пароли вне Git. Уже развёрнутая база `cinema`: резервная копия, затем только новые миграции в порядке нумерации по инструкции DBA. Не повторять 001–006 или демо-seed, не трогать Redmine. Тесты `database/tests/` под соответствующей ролью, включая новые тесты истории, удаления, отчёта и доступа. Финальный скрипт `tools/deploy_cinema.sh` проверяет наличие новых функций и EXECUTE, сборку и CTest перед заменой CGI. Он не применяет SQL автоматически. HTTP-приёмка: `backend/tests/integration/cgi_smoke.py`.

## Дополнение по сверке с ЛР №1–2 (целевой SQL, согласовать с DBA)
- Ограничить `reserve_order`/`reserve_booking` 10 уникальными местами, отказ SQLSTATE 22023 (или отдельно согласованный код), без частичных записей.
- `cinema_dev.seats.seat_type text NOT NULL DEFAULT 'standard' CHECK (seat_type IN ('standard','vip'))` (или эквивалентный тип с теми же JSON-значениями).
- `cinema.add_seat(integer,integer,integer,integer,text) -> integer` (actor,hall,row,number,type), старую 4-аргументную функцию сохранить для standard, избегать неоднозначности default-параметров.
- `cinema.update_seat(integer,integer,integer,integer,text) -> integer` (actor,seat,row,number,type); `cinema.delete_seat(integer,integer)`, `cinema.delete_hall(integer,integer)` -> integer. Admin only. P0002 отсутствует, P0001/23503 конфликт, 42501 запрет. Консервативно запрещать изменение/удаление места, включённого в сеанс; удаление зала — только без сеансов и мест. Синхронизировать с созданием сеанса/резервом.
- `cinema.expire_all_reservations() -> integer` — доверенная техническая функция без actor, только сервисная роль, без произвольного изменения данных: очистить истёкшие резервы, использовать существующий порядок блокировок и `expire_locked`, вернуть количество заказов. Вызов systemd timer; не предоставлять PUBLIC EXECUTE и HTTP endpoint.
- Транзакционный аудит продажи, возврата, погашения — DBA (событие, идентификатор операции, время, результат; actor где доступен без выдумывания, идемпотентность). CGI пишет операционный журнал без секретов, не заменяющий DB-аудит.
- Проверить `get_refund_request` старого контракта (provider, request_id, payment_external_id, amount RUB, currency, status) — теперь используется платежным портом.
