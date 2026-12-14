#!/usr/bin/env bash
# Run from the backend repository, after DBA migrations have been applied.
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
FRONT=${1:-"$ROOT"}
ORIGIN=${CINEMA_ORIGIN:-https://cinema-pm.tail9b94f9.ts.net:8443}
cd "$ROOT"
if [[ -n $(git status --porcelain) || -n $(git -C "$FRONT" status --porcelain) ]]; then
    echo 'Commit or stash local changes before deployment; nothing was installed.' >&2
    exit 1
fi
sudo -v
# Verify exactly the expected service DB/role and new functions, without printing passwords.
result=$(sudo -u www-data env PGSERVICEFILE=/etc/cinema/pg_service.conf \
    psql 'service=cinema' -X -At -v ON_ERROR_STOP=1 <<'SQL'
SELECT current_database() || ':' || current_user;
WITH expected(signature) AS (VALUES
 ('cinema.list_orders(integer)'),
 ('cinema.delete_film(integer,integer)'),
 ('cinema.delete_session(integer,integer)'),
 ('cinema.find_customer(integer,text)'),
 ('cinema.get_reports(integer,date,date,integer)'),
 ('cinema.add_seat(integer,integer,integer,integer,text)'),
 ('cinema.update_seat(integer,integer,integer,integer,text)'),
 ('cinema.delete_seat(integer,integer)'),
 ('cinema.delete_hall(integer,integer)'),
 ('cinema.expire_all_reservations()')
)
SELECT signature FROM expected
WHERE NOT COALESCE(has_function_privilege(current_user, to_regprocedure(signature), 'EXECUTE'), false);
SELECT 'missing cinema_dev.seats.seat_type' WHERE NOT EXISTS (
 SELECT 1 FROM information_schema.columns WHERE table_schema='cinema_dev' AND table_name='seats' AND column_name='seat_type'
);
SQL
)
if [[ "$result" != 'cinema:cinema_app' ]]; then
    printf 'Preflight failed (database/role or missing EXECUTE):\n%s\n' "$result" >&2
    exit 1
fi
sudo apache2ctl configtest
cmake -S backend -B backend/build -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build -j2
ctest --test-dir backend/build --output-on-failure
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
git -C "$FRONT" archive HEAD frontend | tar -xf - -C "$stage"
test -s "$stage/frontend/index.html"
test -s "$stage/frontend/vendor/qr.min.js"
sudo install -d -m 0700 /var/backups/cinema
backup=$(sudo mktemp -d /var/backups/cinema/release.XXXXXXXX)
sudo cp -a /usr/lib/cinema-cgi/cinema.cgi "$backup/"
sudo cp -a /var/www/cinema/frontend "$backup/"
printf 'Backup: %s\n' "$backup"
# Stage binary outside ScriptAlias, then replace in one rename.
tmpbin=$(sudo mktemp /usr/lib/.cinema.cgi.XXXXXXXX)
sudo install -o root -g root -m 0755 backend/build/cinema.cgi "$tmpbin"
sudo mv -fT "$tmpbin" /usr/lib/cinema-cgi/cinema.cgi
# Preserve nested vendor files. No --delete and no rsync dependency.
sudo cp -a "$stage/frontend/." /var/www/cinema/frontend/
sudo chmod -R a+rX /var/www/cinema/frontend/
if ! curl --noproxy '*' -fsS "$ORIGIN/cgi-bin/cinema.cgi?action=movies" | python3 -c 'import json,sys; r=json.load(sys.stdin); assert r["success"] is True and isinstance(r["data"],list)' || \
   ! curl --noproxy '*' -fsS "$ORIGIN/frontend/vendor/qr.min.js" -o /dev/null || \
   ! curl --noproxy '*' -fsS "$ORIGIN/frontend/" -o /dev/null; then
    echo "HTTP smoke check failed; backups are at $backup. See docs/INTEGRATION_HANDOFF_RU.md for rollback." >&2
    exit 1
fi
sha256sum backend/build/cinema.cgi /usr/lib/cinema-cgi/cinema.cgi
echo "Backend $(git rev-parse --short HEAD), frontend $(git -C "$FRONT" rev-parse --short HEAD)"
echo "Deployment complete. Run python3 backend/tests/integration/cgi_smoke.py --write."
