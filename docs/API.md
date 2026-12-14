# Cinema Backend — HTTP API

## 1. General information

Endpoint:

/cgi-bin/cinema.cgi

Supported methods:

- GET
- POST

POST Content-Type:

application/x-www-form-urlencoded

Response Content-Type:

application/json; charset=UTF-8

The action parameter identifies the operation.

## 2. Implementation status

Available in the deployed CGI:

- movies
- sessions
- seats
- validate

Implemented and tested in InMemory storage,
but not yet connected to CGI:

- reserve
- pay
- cancel
- refund
- validate_ticket

Planned:

- order
- admin operations
- reports

The following contracts for new operations
are preliminary integration specifications.

## 3. Movie catalog

GET /cgi-bin/cinema.cgi?action=movies

Response:

```json
{
    "success": true,
    "action": "movies",
    "count": 1,
    "data": [
        {
            "id": 1,
            "title": "Интерстеллар",
            "genre": "Фантастика",
            "duration_minutes": 169,
            "age_rating": 12
        }
    ]
}
```

## 4. Sessions

GET /cgi-bin/cinema.cgi?action=sessions

Response:

```json
{
    "success": true,
    "action": "sessions",
    "count": 1,
    "data": [
        {
            "id": 1,
            "film_id": 1,
            "film_title": "Интерстеллар",
            "hall_id": 1,
            "hall_name": "Зал №1",
            "starts_at": "2027-01-01T18:00:00Z",
            "base_price": "550.00",
            "available_seats": 10,
            "total_seats": 12
        }
    ]
}
```

## 5. Seat map

GET /cgi-bin/cinema.cgi?action=seats&session_id=1

Response:

```json
{
    "success": true,
    "action": "seats",
    "count": 3,
    "data": [
        {
            "id": 1,
            "row_number": 1,
            "seat_number": 1,
            "status": "available"
        },
        {
            "id": 2,
            "row_number": 1,
            "seat_number": 2,
            "status": "reserved"
        },
        {
            "id": 3,
            "row_number": 1,
            "seat_number": 3,
            "status": "sold"
        }
    ]
}
```

Possible seat statuses:

- available
- reserved
- sold

## 6. Input validation

POST parameters:

action=validate&session_id=1&seat_id=4

This operation validates parameter formats only.
It does not create an order or reserve a seat.

## 7. Reservation

POST parameters:

action=reserve&session_id=1&seat_ids=4,5

All selected seats must be submitted in one request.

Response HTTP 201:

```json
{
    "success": true,
    "action": "reserve",
    "data": {
        "id": "order-id",
        "session_id": 1,
        "status": "reserved",
        "total_amount": 110000,
        "created_at": "2027-01-01T15:00:00Z",
        "expires_at": "2027-01-01T15:15:00Z",
        "items": [
            {
                "seat_id": 4,
                "price": 55000
            },
            {
                "seat_id": 5,
                "price": 55000
            }
        ]
    }
}
```

Reservation is atomic.

If any selected seat is unavailable,
the entire operation is rejected.

Reservation duration: 15 minutes.

## 8. Payment

POST parameters:

action=pay&order_id=order-id&attempt_id=attempt-id

The attempt identifier must remain unchanged
when retrying the same payment request.

The server determines the payment amount.

The payment result must come from the server-side
payment adapter, not from the browser.

For the laboratory project, a simulated payment
adapter is planned.

Successful payment response:

```json
{
    "success": true,
    "action": "pay",
    "data": {
        "order_id": "order-id",
        "order_status": "paid",
        "payment": {
            "id": "payment-id",
            "amount": 110000,
            "status": "succeeded"
        },
        "tickets": [
            {
                "id": "ticket-1",
                "order_id": "order-id",
                "session_id": 1,
                "seat_id": 4,
                "price": 55000,
                "status": "issued",
                "issued_at": "2027-01-01T15:02:00Z",
                "used_at": null
            },
            {
                "id": "ticket-2",
                "order_id": "order-id",
                "session_id": 1,
                "seat_id": 5,
                "price": 55000,
                "status": "issued",
                "issued_at": "2027-01-01T15:02:00Z",
                "used_at": null
            }
        ]
    }
}
```

Failed payment response:

```json
{
    "success": true,
    "action": "pay",
    "data": {
        "order_id": "order-id",
        "order_status": "reserved",
        "payment": {
            "id": "payment-id",
            "amount": 110000,
            "status": "failed"
        },
        "tickets": []
    }
}
```

A failed payment preserves the active reservation.
It does not issue tickets.

The success field indicates that the API operation
was processed. The frontend must also inspect
payment.status.

## 9. Order cancellation

POST parameters:

action=cancel&order_id=order-id

Response:

```json
{
    "success": true,
    "action": "cancel",
    "data": {
        "id": "order-id",
        "status": "cancelled"
    }
}
```

Only active unpaid reservations can be cancelled.

Cancellation releases all reserved seats.

Repeated cancellation is idempotent.

## 10. Ticket refund

POST parameters:

action=refund&ticket_id=ticket-1

Response:

```json
{
    "success": true,
    "action": "refund",
    "data": {
        "refund_id": "refund-id",
        "ticket_id": "ticket-1",
        "order_id": "order-id",
        "amount": 55000,
        "ticket_status": "cancelled",
        "order_status": "paid"
    }
}
```

Refunded tickets cannot be used.

Refund releases only the corresponding seat.

An order remains paid after a partial refund.

After all tickets have been refunded,
the order becomes refunded.

Used tickets cannot be refunded.

Refunds after the session starts are currently
prohibited by the preliminary business rules.

## 11. Ticket validation

POST parameters:

action=validate_ticket&ticket_id=ticket-1

Response:

```json
{
    "success": true,
    "action": "validate_ticket",
    "data": {
        "id": "ticket-1",
        "order_id": "order-id",
        "session_id": 1,
        "seat_id": 4,
        "status": "used",
        "used_at": "2027-01-01T17:50:00Z"
    }
}
```

This operation marks a ticket as used.

Repeated admission is prohibited.

Cancelled tickets cannot be used.

## 12. Order retrieval

Planned endpoint:

GET /cgi-bin/cinema.cgi?action=order&order_id=order-id

Must return the current order state and
the current states of its tickets.

Required for restoring the order page
after a browser refresh.

The final response contract is pending.

## 13. Order statuses

- reserved
- paid
- cancelled
- expired
- refunded

## 14. Payment statuses

- succeeded
- failed

## 15. Ticket statuses

- issued
- used
- cancelled

## 16. Money

New order, payment, ticket and refund endpoints
use integer monetary values in kopecks.

Examples:

55000 = 550.00 RUB

110000 = 1100.00 RUB

The existing sessions endpoint preserves
base_price as a decimal string for compatibility.

## 17. Date and time

Date and time values are represented
as ISO 8601 strings in UTC.

Example:

2027-01-01T18:00:00Z

The frontend is responsible for local formatting.

Reservation countdown must be calculated
using expires_at returned by the server.

The server remains authoritative.

## 18. Error responses

New operations will return structured errors:

```json
{
    "success": false,
    "code": "SEAT_UNAVAILABLE",
    "error": "Selected seat is unavailable"
}
```

Planned HTTP statuses:

- 200 OK
- 201 Created
- 400 Bad Request
- 401 Unauthorized
- 403 Forbidden
- 404 Not Found
- 405 Method Not Allowed
- 409 Conflict
- 413 Content Too Large
- 414 URI Too Long
- 415 Unsupported Media Type
- 500 Internal Server Error
- 503 Service Unavailable

Planned error codes:

- INVALID_PARAMETER
- DUPLICATE_SEAT
- SESSION_NOT_FOUND
- SESSION_ALREADY_STARTED
- SEAT_NOT_FOUND
- SEAT_UNAVAILABLE
- ORDER_NOT_FOUND
- ORDER_ALREADY_PAID
- ORDER_CANCELLED
- RESERVATION_EXPIRED
- AMOUNT_MISMATCH
- PAYMENT_CONFLICT
- TICKET_NOT_FOUND
- TICKET_ALREADY_USED
- TICKET_CANCELLED
- UNAUTHORIZED
- FORBIDDEN
- INTERNAL_ERROR

Existing endpoints may return only success
and error without a separate code field.

Frontend must display understandable
localized error messages.

## 19. Security

Administrative operations and ticket validation
must require appropriate permissions.

Customer operations must verify ownership
or authorized access to the order and tickets.

Authentication and authorization mechanisms
are pending integration.

Identifiers alone are not authorization credentials.

The frontend must never access PostgreSQL directly.

The frontend must not determine payment amounts
or confirm successful payments.

## 20. Integration notes

Frontend developers may use the proposed JSON
responses as mock data.

Mock operations must not be presented
as real bookings or payments.

All changes to the HTTP contract should be
coordinated between frontend and backend developers.
