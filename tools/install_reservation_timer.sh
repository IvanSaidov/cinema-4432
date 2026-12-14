#!/usr/bin/env bash
set -euo pipefail
sudo -v
result=$(sudo -u www-data env PGSERVICEFILE=/etc/cinema/pg_service.conf \
    psql 'service=cinema' -XAt -v ON_ERROR_STOP=1 -c "SELECT current_database() || ':' || current_user || ':' || COALESCE(has_function_privilege(current_user,to_regprocedure('cinema.expire_all_reservations()'),'EXECUTE'),false)::text")
[[ "$result" == 'cinema:cinema_app:true' ]] || { echo "Missing maintenance SQL or wrong DB role: $result" >&2; exit 1; }
sudo tee /etc/systemd/system/cinema-expire.service >/dev/null <<'UNIT'
[Unit]
Description=Cinema expired reservation cleanup
After=postgresql.service

[Service]
Type=oneshot
User=www-data
Group=www-data
Environment=PGSERVICEFILE=/etc/cinema/pg_service.conf
ExecStart=/usr/bin/psql service=cinema -X -v ON_ERROR_STOP=1 -c "SELECT cinema.expire_all_reservations()"
NoNewPrivileges=true
PrivateTmp=true
ProtectSystem=strict
ProtectHome=true
TimeoutStartSec=90
UNIT
sudo tee /etc/systemd/system/cinema-expire.timer >/dev/null <<'UNIT'
[Unit]
Description=Run cinema reservation cleanup every minute

[Timer]
OnBootSec=1min
OnUnitInactiveSec=1min
AccuracySec=5s
Unit=cinema-expire.service

[Install]
WantedBy=timers.target
UNIT
sudo systemctl daemon-reload
sudo systemctl start cinema-expire.service
sudo systemctl enable --now cinema-expire.timer
systemctl list-timers cinema-expire.timer --no-pager
