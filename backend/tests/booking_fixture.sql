BEGIN;

CREATE TABLE cinema_dev.orders (
    id UUID PRIMARY KEY DEFAULT gen_random_uuid(),

    session_id INTEGER NOT NULL,
    seat_id INTEGER NOT NULL,

    status VARCHAR(20) NOT NULL DEFAULT 'reserved'
        CHECK (
            status IN (
                'reserved',
                'expired',
                'paid',
                'cancelled',
                'refunded'
            )
        ),

    amount NUMERIC(10, 2) NOT NULL
        CHECK (amount > 0),

    created_at TIMESTAMPTZ NOT NULL
        DEFAULT CURRENT_TIMESTAMP,

    expires_at TIMESTAMPTZ NOT NULL,

    FOREIGN KEY (session_id, seat_id)
        REFERENCES cinema_dev.session_seats(
            session_id,
            seat_id
        ),

    CHECK (expires_at > created_at)
);

CREATE UNIQUE INDEX orders_active_seat_idx
ON cinema_dev.orders (session_id, seat_id)
WHERE status IN ('reserved', 'paid');

-- Read and create orders

GRANT SELECT, INSERT
ON cinema_dev.orders
TO cinema_backend_test;

-- Change order status

GRANT UPDATE (status)
ON cinema_dev.orders
TO cinema_backend_test;

-- Change seat reservation state

GRANT UPDATE (status, reserved_until)
ON cinema_dev.session_seats
TO cinema_backend_test;

COMMIT;
