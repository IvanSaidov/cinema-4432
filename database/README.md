# База данных АИС киноцентра

ЛР №3, группа 4432, вариант 20. Основание модели — ФТ-01–ФТ-12 в изложении таблицы 8 отчёта ЛР №2, оба SQL-фикстура, [контракт БД](https://github.com/IvanSaidov/cinema-4432/blob/2a5dfd9/docs/DATABASE_CONTRACT.md) и исходники `feature/backend` на коммите `2a5dfd9`.

## Модель данных

Каталог сохраняет имена `cinema_dev.films`, `cinema_dev.halls`, `cinema_dev.seats` и `cinema_dev.sessions`. Представление `cinema_dev.session_seats` сохраняет колонки `session_id`, `seat_id`, `hall_id`, `status`, `reserved_until` и значения `available`, `reserved`, `sold`. Три SQL-запроса из `PostgresCatalogRepository` проверены на этой схеме.

| Объект | Что хранит |
|---|---|
| `cinema.users` | Прикладные пользователи, роль, признак активности и хеш пароля. |
| `cinema.auth_sessions` | Сессии входа пользователя. Хранится SHA-256-хеш токена, время создания, срок действия и отметка отзыва. |
| `cinema_dev.films` | Название, жанр, длительность и возрастное ограничение фильма. |
| `cinema_dev.halls`, `cinema_dev.seats` | Залы и физические места с уникальными номерами ряда и места внутри зала. |
| `cinema_dev.sessions` | Фильм, зал, время начала и окончания сеанса, базовая цена. Ограничение GiST исключает пересечения сеансов внутри зала. |
| `cinema.session_seats` | Список мест для каждого сеанса. Составные внешние ключи проверяют совпадение зала. Список заполняется при создании сеанса. |
| `cinema.orders` | Покупатель, сеанс, сумма заказа, срок резерва и статус. Идентификатор UUID. Отложенная проверка проверяет сумму позиций при фиксации транзакции. |
| `cinema.order_items` | Одно место в заказе, цена на момент резерва и состояние `held`, `sold`, `released`. Частичный уникальный индекс запрещает два активных владения одним местом сеанса. |
| `cinema.payments` | Результаты отдельных попыток оплаты. Ключ `(provider, external_id)` позволяет безопасно повторить обработку того же результата. |
| `cinema.tickets` | Один билет на позицию заказа. Внешний ключ допускает ссылку только на успешный платёж того же заказа. Записывается время использования или аннулирования. |
| `cinema.refunds` | Подтверждение или отказ возврата по билету, а также компенсация неподходящего подтверждённого платежа. |

В заказе может быть несколько мест одного сеанса. Физические места принадлежат залу. Состояние места на сеансе вычисляется из активной позиции заказа и срока резерва. Срок хранится в `orders.expires_at` в одном месте. Повтор `session_id` в `order_items` позволяет двумя составными FK проверить, что заказ и выбранное место относятся к одному сеансу.

Сервис передаёт длительность резерва в секундах. Для текущего значения 900 секунд резерв действует до 15 минут. В PostgreSQL конец резерва ограничен временем начала сеанса. Суммы хранятся как `numeric`, валюта RUB, даты как `timestamptz`. Возврат выполняется по отдельному неиспользованному билету. Новые места зала попадают в схему новых сеансов. Уже созданный сеанс сохраняет свой набор мест.

## SQL-контракт

Имена функций ниже относятся к схеме `cinema`. Обозначение `table(...)` означает набор строк с указанными именами и типами колонок. Вызовы чтения по конкретному объекту возвращают одну строку или пустой набор. У `get_order` отсутствующий или недоступный заказ даёт SQL NULL.

### Аутентификация

| Сигнатура | Результат |
|---|---|
| `register_customer(email text, hash text, name text)` | `integer`, ID нового покупателя. Email приводится к нижнему регистру и очищается от краевых пробелов. Хеш передаёт бэкенд в формате Argon2id. |
| `auth_record(email text)` | `table(id integer, password_hash text, role text, display_name text)` для активного пользователя. |
| `create_auth_session(user_id integer, token_hash text)` | `table(session_id uuid, expires_at timestamptz)`. Срок фиксируется на восемь часов от создания. |
| `get_auth_session(token_hash text)` | `table(user_id integer, role text, display_name text, session_id uuid, expires_at timestamptz)`. |
| `get_auth_user(token_hash text)` | Тот же результат, что у `get_auth_session`. Сохранён для совместимости. |
| `revoke_auth_session(token_hash text)` | `boolean`. `true` означает, что отзыв записан. Повторный вызов даёт `false`. |
| `purge_expired_auth_sessions()` | `bigint`, число удалённых истёкших сессий. Доступно владельцу БД. |

Порядок входа в CGI: `auth_record`, проверка пароля через libsodium, генерация 32 случайных байт, кодирование в строку из 64 hex-символов, хеширование именно этой строки SHA-256, затем `create_auth_session`. Исходная строка сохраняется в браузере в `HttpOnly` cookie. Для HTTPS выставляются также `Secure` и `SameSite`, подходящий приложению. В PostgreSQL передаётся только SHA-256 в нижнем регистре.

На каждом защищённом запросе `get_auth_session` проверяет срок, отзыв и активность пользователя. Роль читается из текущей записи пользователя. Отсутствие результата означает, что CGI не должен выполнять защищённую операцию. Из ответа CGI берёт `actor_id`, далее SQL проверяет роль для конкретной операции.

### Заказы и оплата

| Сигнатура | Результат |
|---|---|
| `reserve_order(actor_id integer, session_id integer, seat_ids integer[], customer_id integer DEFAULT NULL, duration_seconds integer DEFAULT 900)` | `uuid`, ID заказа. |
| `reserve_booking(actor_id integer, session_id integer, seat_ids integer[], duration_seconds integer, customer_id integer DEFAULT NULL)` | `jsonb`, заказ в форме для C++. |
| `get_order(actor_id integer, order_id uuid)` | `jsonb`, детали заказа и билетов. Покупатель видит свои заказы, кассир и администратор приложения имеют служебный доступ. |
| `list_orders(actor_id integer)` | `jsonb`, массив объектов в формате `get_order`. Покупатель видит свои заказы, кассир видит все. Остальные роли получают `42501`. |
| `find_customer(actor_id integer, email text)` | `jsonb` с полями `id`, `name`, `email` или SQL `NULL`. Доступно кассиру. |
| `cancel_order(actor_id integer, order_id uuid)` | `text`, состояние после отмены. Повтор для уже отменённого или истёкшего заказа возвращает текущее состояние. |
| `expire_reservations(actor_id integer, session_id integer)` | `integer`, количество освобождённых позиций. Доступно администратору приложения и кассиру. |
| `record_payment(order_id uuid, provider text, external_id text, amount numeric, ok boolean)` | `table(payment_id bigint, payment_status text)`. Сумма передаётся в рублях. Вызывает CGI после проверки результата платёжного адаптера. |
| `get_payment(actor_id integer, provider text, external_id text)` | `table(payment_id bigint, order_id uuid, provider text, external_id text, amount_minor bigint, currency text, payment_status text, recorded_at timestamptz, compensation_status text)`. Доступно владельцу заказа, кассиру и администратору приложения. |

Покупатель передаёт свой ID из сессии, а кассир передаёт ID покупателя пятым параметром `reserve_booking`. При вызове через `PQexecParams` третий параметр имеет строковое представление массива PostgreSQL вида `{2,4}`. В одном заказе допускается до 10 разных мест. При превышении лимита функции `reserve_order` и `reserve_booking` возвращают `22023` до создания заказа. Срок равен меньшему из запрошенной положительной длительности, 900 секунд и времени до начала сеанса. Под блокировкой строки сеанса проверяются все места и актуальная цена. Один вызов оформляет все позиции или откатывается целиком. Частичный уникальный индекс `order_items_occupied_seat_idx` защищает пару `(session_id, seat_id)` для активного резерва и продажи.

При повторном HTTP-запросе CGI может получить платёж через `get_payment`. Тот же ключ `(provider, external_id)` с совпадающими заказом, суммой и результатом возвращает тот же ID через `record_payment`. PostgreSQL обрабатывает гонку по уникальному ключу и на разных сеансах. При несовпадении реквизитов возвращается `CP001`; новый платёж и билеты этого вызова отсутствуют. Отказ сохраняет действующий резерв. Если списание подтверждено после окончания резерва или его нельзя применить по другой причине, платёж хранится как `unapplied`. В `get_payment` можно увидеть последнее состояние его компенсации. Ключ идемпотентности внешнего списания передаёт провайдеру бэкенд.

### Возвраты и проход

| Сигнатура | Результат |
|---|---|
| `get_ticket_refund_context(actor_id integer, ticket_id uuid)` | `table(ticket_id uuid, order_id uuid, payment_id bigint, session_id integer, amount_minor bigint, currency text, eligibility text)`. Доступно владельцу билета и кассиру. |
| `begin_refund(actor_id integer, payment_id bigint, ticket_id uuid, request_id text)` | `bigint`, ID заявки. Кассир передаёт NULL вместо билета для компенсации `unapplied`. |
| `get_refund_request(actor_id integer, refund_id bigint)` | `table(id bigint, provider text, request_id text, payment_external_id text, amount numeric, currency text, status text)`. Сумма в рублях. Доступно владельцу заказа и кассиру. |
| `settle_refund(refund_id bigint, ok boolean)` | `text`, `succeeded` или `failed`. Вызывает CGI после проверки результата платёжного адаптера. |
| `get_refund_result(actor_id integer, refund_id bigint)` | `table(refund_id bigint, ticket_id uuid, order_id uuid, payment_id bigint, amount_minor bigint, currency text, refund_status text, order_status text, ticket_status text, recorded_at timestamptz, settled_at timestamptz)`. Доступно владельцу заказа, кассиру и администратору приложения. |
| `redeem_ticket_details(controller_id integer, ticket_id uuid, session_id integer)` | `jsonb` с информацией о погашенном билете. Ошибки имеют SQLSTATE из таблицы ниже. |
| `redeem_ticket(controller_id integer, ticket_id uuid, session_id integer)` | `boolean`, обёртка совместимости. `false` означает отказ по одной из ошибок `CT001…CT006`. Ошибка роли передаётся вызывающему коду. |

Единый порядок работы с возвратом:

1. CGI получает ID платежа через `get_ticket_refund_context`. Возможные значения `eligibility` — `eligible`, `used`, `cancelled`, `pending`, `session_started`. Это чтение. Окончательная проверка проходит в `begin_refund` под блокировкой сеанса.
2. CGI фиксирует заявку `pending` и завершает транзакцию до обращения к провайдеру. До результата проход блокируется. Для повторного обращения к провайдеру используется прежний `request_id`. Новую заявку для билета после начала сеанса функция отклоняет с `CR001`. Повтор существующего ключа и завершение старой заявки возможны после начала. Компенсация `unapplied` не зависит от начала сеанса.
3. CGI фиксирует ответ провайдера через `settle_refund`. Успех аннулирует билет и освобождает его место. Отказ снимает временную блокировку. При неизвестном результате заявка остаётся в `pending`. `get_refund_result` показывает результат и актуальное состояние заказа, включая `partially_refunded` или `refunded`.

Контролёр передаёт выбранный ID киносеанса вместе с билетом. SQL погашает билет под той же блокировкой сеанса, которой пользуется возврат. Дополнительного окна времени для прохода нет.

### Каталог и отчётность

| Сигнатура | Результат |
|---|---|
| `save_film(actor_id integer, film_id integer, title text, genre text, duration_minutes integer, age_rating integer)` | `integer`, ID фильма. NULL в `film_id` создаёт фильм. |
| `delete_film(actor_id integer, film_id integer)` | `integer`, ID удалённого фильма. Удаление разрешено, если у фильма нет сеансов. |
| `save_hall(actor_id integer, hall_id integer, name text)` | `integer`, ID зала. NULL в `hall_id` создаёт зал. |
| `delete_hall(p_actor integer, p_hall integer)` | `integer`, ID удалённого зала. Зал должен быть без мест и сеансов. |
| `add_seat(actor_id integer, hall_id integer, row_number integer, seat_number integer)` | `integer`, ID места категории `standard`. Уникальны зал, ряд и номер. |
| `add_seat(p_actor integer, p_hall integer, p_row integer, p_number integer, p_type text)` | `integer`, ID места категории `standard` или `vip`. |
| `update_seat(p_actor integer, p_seat integer, p_row integer, p_number integer, p_type text)` | `integer`, ID обновлённого места. |
| `delete_seat(p_actor integer, p_seat integer)` | `integer`, ID удалённого места. |
| `create_session(actor_id integer, film_id integer, hall_id integer, starts_at timestamptz, base_price numeric)` | `integer`, ID сеанса. Цена в рублях. Места автоматически копируются из зала. |
| `move_session(actor_id integer, session_id integer, starts_at timestamptz, base_price numeric)` | `integer`, ID обновлённого сеанса. Начавшийся сеанс и сеанс с заказами менять нельзя. |
| `delete_session(actor_id integer, session_id integer)` | `integer`, ID удалённого сеанса. Удаляет неначавшийся сеанс без заказов и его схему мест. |
| `session_sales(actor_id integer, session_id integer)` | `table(capacity bigint, reserved bigint, sold bigint, collected numeric, refunded numeric)`. Суммы в рублях. |
| `get_reports(actor_id integer, date_from date, date_to date, hall_id integer)` | `jsonb` с объектом `summary`. Доступно администратору приложения. `hall_id = NULL` выбирает все залы. |

Эти операции доступны администратору приложения. Свободные места вычисляются как `capacity - reserved - sold`, чистая выручка как `collected - refunded`. В выручке учитываются применённые оплаты и подтверждённые возвраты билетов. Компенсации неприменённых списаний в неё не входят. Расписание защищено GiST-ограничением по интервалам одного зала. Чтение киносеансов, фильмов и схемы мест выполняется по прежним именам `cinema_dev`. Отсутствующий сеанс и существующий сеанс с пустой схемой различаются в каталоге.

Удаление сеанса и бронирование блокируют одну строку сеанса. Сеанс с любым заказом, включая отменённый, защищён от удаления. Для удаления отсутствующего фильма или сеанса функции возвращают `P0002`. Если связи или время начала запрещают операцию, возвращают `P0001`.

Для существующих мест миграция устанавливает категорию `standard`. Места, включённые в схему хотя бы одного сеанса, защищены от изменения и удаления кодом `P0001`. При создании схемы и редактировании мест операции используют общую блокировку зала.

Внутренние функции `require_role(integer, VARIADIC text[]) → text`, `lock_order_session(uuid) → integer` и `expire_locked(integer, timestamptz) → integer` вызываются бизнес-функциями. Триггерные функции `check_order_total() → trigger` и `populate_session_seats() → trigger` проверяют сумму заказа и заполняют схему мест. `cinema_app` не может вызывать эти функции напрямую.

### Форматы JSON

`reserve_booking` возвращает UUID заказа строкой, цены в копейках, две строки UTC с микросекундами и позиции в порядке `seat_id`.

```json
{
  "id": "41d9deae-1261-42b0-872a-7f9622799df4",
  "session_id": 1,
  "status": "reserved",
  "total_amount_minor": 110000,
  "created_at": "2026-12-14T18:00:00.000000Z",
  "expires_at": "2026-12-14T18:15:00.000000Z",
  "items": [
    {"seat_id": 2, "price_minor": 55000},
    {"seat_id": 4, "price_minor": 55000}
  ]
}
```

`get_order` возвращает все поля заголовка заказа и позиции по следующей схеме. Пример показывает оплаченный заказ с одним билетом. Суммы в полях `total_amount` и `price` выражены в рублях. Поля с суффиксом `_minor` выражены в копейках. Время в JSON содержит смещение часового пояса, на стороне CGI его можно нормализовать в UTC. ID платежа и поля билета до оплаты имеют значение `null`. `refund_pending` имеет тип boolean. Просроченный резерв отображается как `expired`, его удержанные позиции как `released` даже до физической очистки.

```json
{
  "id": "41d9deae-1261-42b0-872a-7f9622799df4",
  "customer_id": 1, "session_id": 1, "status": "paid",
  "total_amount": 550.00, "total_amount_minor": 55000, "currency": "RUB",
  "created_at": "2026-12-14T18:00:00+00:00", "expires_at": "2026-12-14T18:15:00+00:00",
  "paid_payment_id": 5,
  "items": [
    {
      "id": 8, "order_id": "41d9deae-1261-42b0-872a-7f9622799df4",
      "session_id": 1, "seat_id": 2, "price": 550.00, "price_minor": 55000,
      "status": "sold", "ticket_id": "a9f82d99-c746-4cc7-98dc-8d3e2acc7ea1",
      "ticket_status": "issued", "issued_at": "2026-12-14T18:02:21+00:00",
      "used_at": null, "voided_at": null, "refund_pending": false
    }
  ]
}
```

`list_orders` возвращает объекты того же формата от новых к старым по `created_at`. При одинаковом времени порядок определяется по UUID. Если доступных заказов нет, результат — `[]`. CGI передаёт `actor_id` из проверенной пользовательской сессии.

`find_customer` ищет активного покупателя по точному совпадению после удаления пробелов по краям и приведения адреса к нижнему регистру. Ответ имеет вид `{"id":42,"name":"Анна","email":"anna@example.test"}`. Если покупатель не найден, функция возвращает SQL `NULL`. Для пользователя без активной роли кассира возвращает SQLSTATE `42501`.

`get_reports` включает обе даты периода по Москве. Применённые оплаты входят в отчёт по `payments.recorded_at`, подтверждённые возвраты билетов — по `refunds.settled_at`, показатели мест — по `sessions.starts_at`. Суммы возвращаются целыми копейками. Процент заполняемости равен доле проданных мест в общей вместимости с округлением до двух знаков. При нулевой вместимости процент равен нулю. Некорректный диапазон дат возвращает `22023`.

```json
{
  "summary": {
    "session_count": 2,
    "capacity": 24,
    "sold_seats": 1,
    "reserved_seats": 0,
    "sales_amount": 110000,
    "refund_amount": 55000,
    "net_revenue": 55000,
    "occupancy_percent": 4.17
  }
}
```

`redeem_ticket_details` возвращает `id` и `order_id` строками UUID; `session_id`, `seat_id` и `price_minor` числами; `status` со значением `used`; `issued_at` и `used_at` строками UTC с микросекундами. HTTP-структура формируется CGI.

### SQLSTATE

Адаптер сохраняет SQLSTATE из `PQresultErrorField(result, PG_DIAG_SQLSTATE)`. Бизнес-вызовы выполняются с `READ COMMITTED`. CGI проверяет подлинность ответов платёжного провайдера до вызова функций подтверждения. Эти подтверждения относятся к доверенным событиям провайдера, пользовательские действия проходят проверку `actor_id`.

| Код | Причина |
|---|---|
| `CB001`, `CB002`, `CB003`, `CB004` | `InvalidSessionId`, `EmptySeatSelection`, `InvalidSeatId`, `DuplicateSeat` соответственно. |
| `CB005`, `CB006`, `CB007`, `CB008` | `SessionNotFound`, `SessionAlreadyStarted`, `SeatNotFound`, `SeatUnavailable` соответственно. |
| `CP001` | Внешний ключ платежа уже связан с другими реквизитами. |
| `CR001` | Новая заявка на возврат билета подана после начала сеанса. |
| `CT001`, `CT002`, `CT003` | Некорректный ID билета, неизвестный билет, билет уже использован. |
| `CT004`, `CT005`, `CT006` | Билет аннулирован, возврат в обработке, билет относится к другому сеансу. |
| `42501`, `P0002`, `P0001` | Запрещённое действие, объект не найден, действие не подходит к текущему состоянию. |
| `22023`, `22P02`, `23503`, `23505`, `23514`, `23P01` | Некорректный параметр, неверный формат значения, нарушение внешнего ключа, уникальный конфликт, нарушение ограничения проверки, пересечение сеансов. |

## Разграничение прав

| Роль PostgreSQL | Права |
|---|---|
| `cinema_db_admin` | Владелец базы и схем. Разворачивает миграции, управляет объектами и выполняет административные проверки. |
| `cinema_app` | Подключается к прикладной базе, читает каталог и вызывает перечисленные операции. Прямых прав записывать заказы, позиции и билеты или читать таблицы пользователей и сессий нет. |

`PUBLIC` лишён `CONNECT` к прикладной БД. Настройки `pg_hba.conf` и пароли управляются на сервере отдельно. Для стенда с CGI на той же ВМ достаточно подключения по `127.0.0.1` с SCRAM-аутентификацией. Веб-интерфейс работает через CGI. Секреты подключения и хеши реальных паролей хранятся вне Git.

## Развёртывание

Команды выполняются из корня проекта на стенде. Установи PostgreSQL 17 на Debian и проверь кластер.

```bash
sudo apt install postgresql postgresql-contrib
pg_lsclusters
```

Создай прикладную БД и открой административный сеанс.

```bash
sudo -u postgres psql -X -d postgres < database/bootstrap.sql
sudo -u postgres psql -X -d postgres
```

Внутри `psql` задай два отдельных пароля и выйди.

```text
\password cinema_db_admin
\password cinema_app
\q
```

Примени миграции и загрузи демонстрационные данные.

```bash
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -f database/migrate.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/seeds/demo.sql
```

Скрипты миграций рассчитаны на пустую прикладную БД и применяются один раз в порядке нумерации. Тестовые данные из `seeds/demo.sql` рассчитаны на отдельный стенд. Временная база `cinema_backend_test`, её фикстуры и база Redmine остаются отдельными. В `cinema` запускаются только скрипты из `database/`.

На существующем стенде запускай только недостающие миграции по порядку. Если уже установлены миграции 001–010, начни с `011_seat_catalog.sql`, затем запусти `012_booking_seat_limit.sql`.

```bash
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/migrations/007_order_history.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/migrations/008_find_customer.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/migrations/009_period_reports.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/migrations/010_catalog_deletions.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/migrations/011_seat_catalog.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/migrations/012_booking_seat_limit.sql
```

### Учётные записи для демонстрации

После `seeds/demo.sql` загрузи пять Argon2id-хешей, которые Сергей сгенерирует через libsodium `crypto_pwhash_str` с Argon2id. Хеши подготавливаются для `buyer@example.test`, `other@example.test`, `cashier@example.test`, `controller@example.test` и `admin@example.test`.

```bash
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -f database/seeds/demo_passwords.sql
```

Скрипт интерактивно попросит пять кодированных Argon2id-хешей. В базе будет сохранена строка результата libsodium целиком, со схемой, параметрами, солью и хешем. CGI вызывает `crypto_pwhash_str_verify`. Пароли и рабочие хеши этих учётных записей хранятся вне Git.

Для CGI меняются настройки подключения на `dbname=cinema`, `user=cinema_app`, `host=127.0.0.1` и пароль. Действующие запросы каталога сохраняют свои имена. Методам будущих PostgreSQL-репозиториев соответствует таблица контрактов выше.

## Проверки и резервное копирование

```bash
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/workflow.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/booking_contract.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/refund_and_admission.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/auth_sessions.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/final_contract.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/order_history.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/customer_lookup.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/period_reports.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/catalog_deletions.sql
psql -X -h 127.0.0.1 -U cinema_db_admin -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/seat_catalog.sql
psql -X -h 127.0.0.1 -U cinema_app -d cinema -W -v ON_ERROR_STOP=1 -f database/tests/access.sql
```

Первые десять сценариев откатывают тестовые изменения. `workflow.sql` проверяет бронирование, оплату, выпуск билетов, отмену, истечение, частичный возврат и проход. `booking_contract.sql` проверяет JSON, сумму, длительность, отказ при выборе 11 мест и все восемь кодов CB001–CB008. `refund_and_admission.sql` проверяет запрет новой заявки после начала, завершение уже созданной заявки, восстановление данных билета из заказа и контроль прохода. `auth_sessions.sql` проверяет время жизни, срок ровно на границе, повтор хеша, актуальную роль, отключение пользователя, отзыв и права на таблицу. `final_contract.sql` проверяет ограничения времени, повтор платежа, видимость заказа, полный возврат, позднюю компенсацию и операции администратора. `order_history.sql` проверяет видимость заказов по ролям, пустой массив, актуальные статусы и порядок. `customer_lookup.sql` проверяет точный поиск с нормализацией адреса, активность учётных записей и доступ только для кассира. `period_reports.sql` проверяет московские границы периода, учёт возврата отдельно от оплаты, фильтр зала, заполняемость и права администратора. `catalog_deletions.sql` проверяет права и защиту сеансов с заказами. `seat_catalog.sql` проверяет категории мест, совместимость старой сигнатуры и защиту схемы сеанса. `access.sql` проверяет права вызова истории, поиска, отчёта и операций с каталогом под ролью `cinema_app` при закрытом доступе к их исходным таблицам. Для проверки гонки в двух сессиях `psql` начни на одном сеансе резерв с пересекающимися списками мест. Оставь первому подключению открытый `BEGIN`, запусти второе резервирование, затем выполни `COMMIT` в первом. Второе получает `CB008`, а все остальные места из его заявки остаются свободны.

Для воспроизведения гонки платежей на отдельной БД с только что загруженным `seeds/demo.sql` открой два подключения. В первом создай заказ на сеанс 1, во втором — на сеанс 2. Сохрани возвращённые UUID. Оба заказа ниже стоят 550 рублей.

```sql
-- Подключение A
SELECT cinema.reserve_order(1, 1, ARRAY[1]);
-- Подключение B
SELECT cinema.reserve_order(2, 2, ARRAY[1]);
```

В A выполни `BEGIN`, затем вызови `record_payment` для первого заказа с `provider = 'demo'`, `external_id = 'race-payment'`, суммой 550 и `ok = true`. В B вызови ту же функцию с тем же внешним ключом для второго заказа. B ждёт. После `COMMIT` в A подключение B получает `CP001`; второй заказ остаётся зарезервированным. Повтори исходный вызов для первого заказа и сравни ID платежа.

Для гонки возврата с проходом оставь в A открытой транзакцию после `begin_refund` и вызови `redeem_ticket_details` в B для того же билета. После фиксации A в B будет `CT005`. Зафиксируй отказ возврата через `settle_refund(refund_id, false)`. Затем оставь открытой транзакцию с успешным погашением в A и повтори `begin_refund` с другим ключом заявки в B. После фиксации A в B будет `P0001`.

### Результаты проверки

| Проверка | Результат |
|---|---|
| PostgreSQL 17.12 и чистое развёртывание | Миграции и тестовые данные загрузились. Обновления 004–012 прошли на БД с уже оформленным заказом и билетом. |
| Тесты SQL | Все одиннадцать скриптов прошли. Они проверяют лимит 10 мест, начало сеанса, 15-минутный предел резерва, позднюю оплату, частичные и полные возвраты, отчётность, административные ограничения и доступ ролей. |
| PostgreSQL с двумя одновременными подключениями | При общем месте один резерв принят, второй отклонён целиком. Проверено истечение во время ожидания блокировки. |
| Один ключ оплаты на разных сеансах | Один платёж и один комплект билетов. Второй вызов получает `CP001`, его заказ сохраняет резерв. Повтор первой операции возвращает тот же ID. |
| Гонка возврата с проходом | Проверены оба порядка блокировки. При первой заявке возврата попытка прохода получает `CT005`. При первом погашении возврат отклоняется. Повторный проход получает `CT003`. |
| Удаление сеанса одновременно с бронированием | Если первым принят заказ, удаление получает `P0001`. Если первым удалён сеанс, бронирование получает `CB005`. Создание сеанса защищает фильм от одновременного удаления. |
| Удаление места одновременно с созданием сеанса | Если сеанс создан первым, место сохраняется и удаление получает `P0001`. Если место удалено первым, в схему сеанса входят остальные места зала. |
| Аутентификация | Проверены регистрация с Argon2id, входная запись, срок сессии, отзыв, актуальная роль, отключённый пользователь, очистка и доступы. Пять хешей сгенерированы libsodium, загружены и проверены его функцией верификации отдельно от CGI. |
| Каталог | Три запроса из `PostgresCatalogRepository` на `2a5dfd9` выполнены без правок. Запрос мест различает неизвестный сеанс, сеанс без мест и сеанс со схемой. |

Сквозная работа HTTP зависит от подключения PostgreSQL-адаптеров в ветке бэкенда.

Создай резервную копию и восстанови её в отдельную базу на том же кластере.

```bash
pg_dump -h 127.0.0.1 -U cinema_db_admin -W -Fc -f cinema.dump cinema
sudo -u postgres createdb -O cinema_db_admin cinema_restore
sudo -u postgres psql -X -d postgres -c 'REVOKE ALL ON DATABASE cinema_restore FROM PUBLIC'
pg_restore -h 127.0.0.1 -U cinema_db_admin -W --exit-on-error -d cinema_restore cinema.dump
```

Проверь каталог в `cinema_restore` под владельцем БД. Доступ `cinema_app` к копии выдаётся отдельно, если копия нужна для теста CGI.
