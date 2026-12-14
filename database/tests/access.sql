-- Run authenticated as cinema_app after migrations and the demonstration seed.
DO $$
BEGIN
    ASSERT current_user = 'cinema_app';
    ASSERT (SELECT count(*) FROM cinema_dev.films) > 0;
    ASSERT NOT has_table_privilege('cinema.orders', 'SELECT');
    ASSERT has_function_privilege('cinema.list_orders(integer)', 'EXECUTE');
    ASSERT jsonb_typeof(cinema.list_orders((SELECT id FROM cinema.auth_record('buyer@example.test')))) = 'array';
    ASSERT NOT has_table_privilege('cinema.orders', 'INSERT');
    ASSERT NOT has_table_privilege('cinema.tickets', 'UPDATE');
    ASSERT NOT has_table_privilege('cinema.users', 'SELECT');
    ASSERT has_function_privilege('cinema.find_customer(integer,text)', 'EXECUTE');
    ASSERT cinema.find_customer(
        (SELECT id FROM cinema.auth_record('cashier@example.test')), 'buyer@example.test'
    )->>'email' = 'buyer@example.test';
    ASSERT has_function_privilege('cinema.get_reports(integer,date,date,integer)', 'EXECUTE');
    ASSERT jsonb_typeof(cinema.get_reports(
        (SELECT id FROM cinema.auth_record('admin@example.test')), current_date, current_date, NULL
    )->'summary') = 'object';
    ASSERT NOT has_table_privilege('cinema.payments', 'SELECT');
    ASSERT NOT has_table_privilege('cinema.refunds', 'SELECT');
    ASSERT has_function_privilege('cinema.delete_film(integer,integer)', 'EXECUTE');
    ASSERT has_function_privilege('cinema.delete_session(integer,integer)', 'EXECUTE');
    ASSERT NOT has_table_privilege('cinema_dev.films', 'DELETE');
    ASSERT NOT has_table_privilege('cinema_dev.sessions', 'DELETE');
    ASSERT has_function_privilege('cinema.add_seat(integer,integer,integer,integer,text)', 'EXECUTE');
    ASSERT has_function_privilege('cinema.update_seat(integer,integer,integer,integer,text)', 'EXECUTE');
    ASSERT has_function_privilege('cinema.delete_seat(integer,integer)', 'EXECUTE');
    ASSERT has_function_privilege('cinema.delete_hall(integer,integer)', 'EXECUTE');
    ASSERT NOT has_function_privilege('cinema.lock_editable_seat(integer)', 'EXECUTE');
    ASSERT NOT has_table_privilege('cinema_dev.seats', 'UPDATE');
    ASSERT NOT has_schema_privilege('cinema', 'CREATE');
    ASSERT NOT has_function_privilege('cinema.expire_locked(integer,timestamptz)', 'EXECUTE');
    ASSERT has_function_privilege('cinema.reserve_booking(integer,integer,integer[],integer,integer)', 'EXECUTE');
    BEGIN
        PERFORM cinema.create_session(1, 1, 1, now() + interval '1 day', 550);
        RAISE EXCEPTION 'A customer cannot create a session';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
END;
$$;
