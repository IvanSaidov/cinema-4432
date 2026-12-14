\set ON_ERROR_STOP on

SELECT 'CREATE ROLE cinema_db_admin LOGIN'
WHERE NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'cinema_db_admin')
\gexec
SELECT 'CREATE ROLE cinema_app LOGIN'
WHERE NOT EXISTS (SELECT FROM pg_roles WHERE rolname = 'cinema_app')
\gexec

SELECT 'CREATE DATABASE cinema OWNER cinema_db_admin'
WHERE NOT EXISTS (SELECT FROM pg_database WHERE datname = 'cinema')
\gexec

-- An existing database with a different owner requires a separate deployment decision.
SELECT (pg_get_userbyid(datdba) = 'cinema_db_admin') AS owned_by_cinema_admin
FROM pg_database WHERE datname = 'cinema'
\gset
\if :owned_by_cinema_admin
REVOKE ALL ON DATABASE cinema FROM PUBLIC;
GRANT CONNECT ON DATABASE cinema TO cinema_db_admin, cinema_app;
\else
DO $$ BEGIN RAISE EXCEPTION 'Existing database cinema has a different owner'; END $$;
\endif
