\set ON_ERROR_STOP on
\ir migrations/001_schema.sql
\ir migrations/002_operations.sql
\ir migrations/003_privileges.sql
\ir migrations/004_refunds_and_admission.sql
\ir migrations/005_auth_sessions.sql
\ir migrations/006_final_contract.sql
\ir migrations/007_order_history.sql
\ir migrations/008_find_customer.sql
\ir migrations/009_period_reports.sql
\ir migrations/010_catalog_deletions.sql
\ir migrations/011_seat_catalog.sql
\ir migrations/012_booking_seat_limit.sql
