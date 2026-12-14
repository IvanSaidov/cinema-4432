BEGIN;
REVOKE ALL ON SCHEMA public, cinema, cinema_dev FROM PUBLIC;
REVOKE ALL ON ALL TABLES IN SCHEMA cinema, cinema_dev FROM PUBLIC;
REVOKE ALL ON ALL SEQUENCES IN SCHEMA cinema FROM PUBLIC;
-- Limit public EXECUTE to no application routines, leaving the trusted extension intact.
GRANT USAGE ON SCHEMA cinema, cinema_dev TO cinema_app;
GRANT SELECT ON ALL TABLES IN SCHEMA cinema_dev TO cinema_app;
GRANT EXECUTE ON FUNCTION
    cinema.auth_record(text),
    cinema.register_customer(text, text, text),
    cinema.reserve_order(integer, integer, integer[], integer, integer),
    cinema.reserve_booking(integer, integer, integer[], integer, integer),
    cinema.expire_reservations(integer, integer),
    cinema.cancel_order(integer, uuid),
    cinema.record_payment(uuid, text, text, numeric, boolean),
    cinema.begin_refund(integer, bigint, uuid, text),
    cinema.settle_refund(bigint, boolean),
    cinema.redeem_ticket(integer, uuid, integer),
    cinema.get_order(integer, uuid),
    cinema.get_refund_request(integer, bigint),
    cinema.create_session(integer, integer, integer, timestamptz, numeric),
    cinema.move_session(integer, integer, timestamptz, numeric),
    cinema.save_film(integer, integer, text, text, integer, integer),
    cinema.save_hall(integer, integer, text),
    cinema.add_seat(integer, integer, integer, integer),
    cinema.session_sales(integer, integer)
TO cinema_app;

COMMIT;
