#!/usr/bin/env python3
"""Exercise the closed cinema lab stand; --write creates labelled test data."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta, timezone
from getpass import getpass
from http.cookiejar import CookieJar
from http.cookies import SimpleCookie
import json
import os
from pathlib import Path
import subprocess
import sys
import time
from urllib.error import HTTPError
from urllib.parse import urlencode, urlsplit
from urllib.request import build_opener, HTTPCookieProcessor, ProxyHandler, Request
from uuid import uuid4
from zoneinfo import ZoneInfo

DEFAULT_ORIGIN = 'https://cinema-pm.tail9b94f9.ts.net:8443'
ROLES = {'buyer': 'customer', 'other': 'customer', 'cashier': 'cashier',
         'controller': 'controller', 'admin': 'admin'}


def require(condition, message):
    if not condition:
        raise AssertionError(message)


class Client:
    def __init__(self, origin, binary=None):
        self.origin = origin
        self.binary = binary
        self.cookie = ''
        self.opener = build_opener(ProxyHandler({}), HTTPCookieProcessor(CookieJar()))
        self.user = None

    def call(self, action, method='GET', *, status=200, code=None, origin=None,
             payment_result=None, maintenance=False, **fields):
        raw = urlencode({'action': action, **fields}).encode('ascii')
        request_origin = self.origin if origin is None else origin
        if self.binary:
            env = dict(os.environ)
            env.update(REQUEST_METHOD=method, QUERY_STRING=raw.decode() if method == 'GET' else '',
                       CONTENT_TYPE='application/x-www-form-urlencoded',
                       CONTENT_LENGTH=str(len(raw)) if method == 'POST' else '0',
                       CINEMA_ORIGIN=self.origin, HTTP_ORIGIN=request_origin,
                       HTTP_COOKIE=self.cookie)
            env.pop('CINEMA_DEMO_PAYMENT_RESULT', None)
            env.pop('CINEMA_MAINTENANCE_MODE', None)
            if maintenance:
                env['CINEMA_MAINTENANCE_MODE'] = '1'
            if payment_result:
                env['CINEMA_DEMO_PAYMENT_RESULT'] = payment_result
            proc = subprocess.run([self.binary], input=raw if method == 'POST' else b'',
                                  capture_output=True, env=env, timeout=30, check=True)
            header, sep, body = proc.stdout.partition(b'\r\n\r\n')
            require(bool(sep), 'Malformed CGI headers')
            headers = dict(line.decode().split(': ', 1) for line in header.split(b'\r\n'))
            actual = int(headers.get('Status', '200').split()[0])
            if 'Set-Cookie' in headers:
                cookie = SimpleCookie(headers['Set-Cookie'])
                if 'cinema_session' in cookie:
                    value = cookie['cinema_session'].value
                    self.cookie = 'cinema_session=' + value if value else ''
        else:
            require(payment_result is None and not maintenance, 'Simulation overrides require --cgi')
            url = self.origin + '/cgi-bin/cinema.cgi'
            if method == 'GET':
                url += '?' + raw.decode()
            request = Request(url, method=method, data=raw if method == 'POST' else None,
                              headers={'Origin': request_origin, 'Accept': 'application/json',
                                       'Content-Type': 'application/x-www-form-urlencoded'})
            try:
                response = self.opener.open(request, timeout=30)
            except HTTPError as exc:
                response = exc
            with response:
                actual, body = response.status, response.read()
        try:
            result = json.loads(body)
        except (ValueError, UnicodeError) as exc:
            raise AssertionError(f'{action}: response is not JSON (HTTP {actual})') from exc
        # Never print passwords, cookie headers, or the complete order history.
        expected = status if isinstance(status, tuple) else (status,)
        require(actual in expected, f'{action}: expected {expected}; got {actual}, code={result.get("code")}')
        require(result.get('success') is (actual < 400), f'{action}: invalid success flag')
        if code:
            require(result.get('code') == code, f'{action}: expected {code}, got {result.get("code")}')
        return result.get('data') if actual < 400 else result

    def login(self, name):
        password = os.environ.get('CINEMA_TEST_PASSWORD_' + name.upper())
        if password is None:
            password = getpass(f'Пароль {name}@example.test: ')
        self.user = self.call('login', 'POST', email=name + '@example.test', password=password)
        require(self.user['role'] == ROLES[name], f'{name}: incorrect role')
        require(self.call('me') == self.user, f'{name}: inconsistent identity')
        print('[PASS] login/me:', name, flush=True)

    def logout(self):
        self.call('logout', 'POST')
        self.call('me', status=401, code='UNAUTHORIZED')


def report(client, start, end, hall=None):
    fields = {'date_from': start, 'date_to': end}
    if hall is not None:
        fields['hall_id'] = hall
    data = client.call('reports', **fields)
    summary = data.get('summary', data)
    for key in ('session_count', 'capacity', 'sold_seats', 'reserved_seats',
                'sales_amount', 'refund_amount', 'net_revenue'):
        require(type(summary.get(key)) is int, f'reports: non-integer or missing {key}')
    require(summary['sold_seats'] >= 0 and summary['reserved_seats'] >= 0 and
            summary['sold_seats'] + summary['reserved_seats'] <= summary['capacity'], 'reports: invalid capacity')
    require(summary['sales_amount'] - summary['refund_amount'] == summary['net_revenue'], 'reports: invalid net')
    require(0 <= summary['occupancy_percent'] <= 100, 'reports: invalid occupancy')
    return summary


def order_ids(client):
    data = client.call('orders')
    require(isinstance(data, list), 'orders: expected array')
    for order in data:
        require(isinstance(order['items'], list) and isinstance(order['tickets'], list), 'orders: invalid shape')
        require(sum(x['price'] for x in order['items']) == order['total_amount'], 'orders: invalid sum')
    return data


def run(args):
    clients = {name: Client(args.origin, args.cgi) for name in ROLES}
    guest = Client(args.origin, args.cgi)
    buyer, other, cashier, controller, admin = (clients[n] for n in ROLES)
    try:
        require(isinstance(guest.call('movies'), list), 'movies not array')
        require(isinstance(guest.call('sessions'), list), 'sessions not array')
        guest.call('me', status=401, code='UNAUTHORIZED')
        guest.call('reserve', 'POST', status=401, code='UNAUTHORIZED', session_id=1, seat_ids=1)
        print('[PASS] public catalog and anonymous access')
        for name, client in clients.items():
            client.login(name)
        buyer.call('reports', status=403, code='FORBIDDEN', date_from='2026-01-01', date_to='2026-12-31')
        buyer.call('validate_ticket', 'POST', status=403, code='FORBIDDEN', ticket_id=str(uuid4()), session_id=1)
        controller.call('reserve', 'POST', status=403, code='FORBIDDEN', session_id=1, seat_ids=1)
        buyer.call('reserve', 'POST', origin='https://invalid.example', status=403, code='FORBIDDEN', session_id=1, seat_ids=1)
        buyer.call('reserve', 'POST', status=400, code='INVALID_PARAMETER', session_id=0, seat_ids=1)
        if args.cgi or not args.legacy:
            buyer.call('reserve', 'POST', status=400, code='INVALID_PARAMETER', session_id=1,
                       seat_ids=','.join(map(str, range(1,12))))
        if args.cgi:
            buyer.call('me', maintenance=True)
            guest.call('movies', maintenance=True)
            buyer.call('reserve', 'POST', maintenance=True, status=503, code='MAINTENANCE_MODE', session_id=1, seat_ids=1)
            admin.call('save_hall', 'POST', maintenance=True, status=503, code='MAINTENANCE_MODE', name='not-created')
            print('[PASS] isolated maintenance mode')
        print('[PASS] validation, role checks, Origin and 10-seat limit')
        now = datetime.now(timezone.utc)
        moscow = now.astimezone(ZoneInfo('Europe/Moscow'))
        today = moscow.date().isoformat()
        end = (moscow.date() + timedelta(days=4)).isoformat()
        if not (args.legacy and args.cgi):
            report(admin, today, end)
            print('[PASS] report schema')
        else:
            print('[SKIP] new reporting SQL not yet installed')
        if not args.legacy:
            own = order_ids(buyer)
            require(all(o['customer_id'] == buyer.user['id'] for o in own), 'orders: foreign order visible')
            require(all(o['customer_id'] == other.user['id'] for o in order_ids(other)), 'orders: foreign order visible')
            require({o['id'] for o in own} <= {o['id'] for o in order_ids(cashier)}, 'cashier history incomplete')
            controller.call('orders', status=403, code='FORBIDDEN')
            admin.call('orders', status=403, code='FORBIDDEN')
            buyer.call('find_customer', status=403, code='FORBIDDEN', email='other@example.test')
            found = cashier.call('find_customer', email='other@example.test')
            require(found['id'] == other.user['id'], 'find_customer: wrong user')
            cashier.call('find_customer', status=404, code='CUSTOMER_NOT_FOUND', email=f'{uuid4().hex}@example.test')
            print('[PASS] history isolation and cashier lookup')
        else:
            print('[SKIP] history and customer lookup: waiting for DBA')
        if not args.write:
            print('[SKIP] business mutations (use --write on lab stand)')
            return

        suffix = 'IT-' + uuid4().hex[:12]
        registered_email = suffix.lower() + '@example.test'
        new_password = uuid4().hex + '!'  # transient, not persisted in the script or logs
        guest.call('register', 'POST', status=400, code='INVALID_PARAMETER', email=registered_email, password='short', name=suffix)
        reg = guest.call('register', 'POST', status=201, email=registered_email, password=new_password, name=suffix)
        require(reg['role'] == 'customer', 'registration must create customer')
        guest.call('register', 'POST', status=409, code='EMAIL_ALREADY_EXISTS', email=registered_email, password=new_password, name=suffix)
        guest.call('me', status=401, code='UNAUTHORIZED')
        newcomer = Client(args.origin, args.cgi)
        newcomer.call('login', 'POST', email=registered_email, password=new_password)
        try:
            require(newcomer.call('me')['id'] == reg['id'], 'new account login')
            if not args.legacy:
                require(order_ids(newcomer) == [], 'new user has orders')
        finally:
            newcomer.logout()
        print('[PASS] registration, duplicate email and new account login')
        # Dedicated fixture; do not mutate any existing user orders or sessions.
        film = admin.call('save_film', 'POST', title=suffix, genre='Test', duration_minutes=90, age_rating=12)['id']
        hall = admin.call('save_hall', 'POST', name=suffix)['id']
        print(f'[FIXTURE] {suffix}: film={film}, hall={hall}', flush=True)
        admin.call('save_film', 'POST', id=film, title=suffix, genre='Test', duration_minutes=95, age_rating=12)
        admin.call('save_hall', 'POST', id=hall, name=suffix)
        for i in range(1, 11):
            category = {} if args.legacy else {'seat_type': 'vip' if i == 2 else 'standard'}
            admin.call('add_seat', 'POST', hall_id=hall, row_number=1, seat_number=i, **category)
        if not args.legacy:
            temp_hall = admin.call('save_hall', 'POST', name=suffix+'-DELETE')['id']
            temp_seat = admin.call('add_seat', 'POST', hall_id=temp_hall, row_number=1, seat_number=1, seat_type='vip')['id']
            require(admin.call('update_seat', 'POST', seat_id=temp_seat, row_number=2, seat_number=3, seat_type='standard')['id'] == temp_seat, 'update seat')
            updated = admin.call('hall_seats', hall_id=temp_hall)[0]
            require(updated['row_number'] == 2 and updated['seat_number'] == 3 and updated['seat_type'] == 'standard', 'updated seat attributes')
            require(admin.call('delete_seat', 'POST', seat_id=temp_seat)['id'] == temp_seat, 'delete seat')
            require(admin.call('delete_hall', 'POST', hall_id=temp_hall)['id'] == temp_hall, 'delete hall')
            print('[PASS] seat category and hall/seat CRUD')
        require(len(admin.call('hall_seats', hall_id=hall)) == 10, 'hall map size')
        start = (now + timedelta(days=2)).replace(microsecond=0)
        iso = lambda x: x.isoformat(timespec='seconds')
        first_start = start.isoformat(timespec='milliseconds') if args.cgi or not args.legacy else iso(start)
        session = admin.call('create_session', 'POST', film_id=film, hall_id=hall, starts_at=first_start, base_price='550.00')['id']
        second = admin.call('create_session', 'POST', film_id=film, hall_id=hall, starts_at=iso(start + timedelta(hours=4)), base_price='550.00')['id']
        admin.call('move_session', 'POST', session_id=second, starts_at=iso(start + timedelta(hours=5)), base_price='550.00')
        seats = [s['id'] for s in guest.call('seats', session_id=session) if s['status'] == 'available']
        require(len(seats) == 10, 'session seats not copied')
        if not args.legacy:
            require(next(s for s in guest.call('seats', session_id=session) if s['seat_number'] == 2)['seat_type'] == 'vip', 'VIP category not propagated')
        print(f'[PASS] real catalog mutations; sessions {session}, {second}')

        def reserve(client, indexes, **extra):
            return client.call('reserve', 'POST', status=201, session_id=session,
                               seat_ids=','.join(str(seats[i]) for i in indexes), **extra)

        def seat_status(index):
            return next(s['status'] for s in guest.call('seats', session_id=session) if s['id'] == seats[index])

        maximum = reserve(buyer, range(10))
        require(len(maximum['items']) == 10, '10-seat reserve not accepted')
        buyer.call('cancel', 'POST', order_id=maximum['id'])
        require(all(seat_status(i) == 'available' for i in range(10)), '10-seat cancellation')
        print('[PASS] maximum 10-seat booking and cancellation')

        # Two independent identities submit a competing reserve simultaneously.
        def race(client):
            return client.call('reserve', 'POST', status=(201, 409), session_id=session, seat_ids=seats[2])
        with ThreadPoolExecutor(max_workers=2) as pool:
            results = list(pool.map(race, (buyer, other)))
        winners = [(client, result) for client, result in zip((buyer, other), results) if 'id' in result]
        losers = [r for r in results if 'id' not in r]
        require(len(winners) == len(losers) == 1 and losers[0]['code'] == 'SEAT_UNAVAILABLE', 'double booking race')
        winner, reserved = winners[0]
        winner.call('cancel', 'POST', order_id=reserved['id'])
        require(seat_status(2) == 'available', 'cancel did not release seat')
        print('[PASS] competing reserve and cancellation')

        order = reserve(buyer, [0, 1])
        oid = order['id']
        require(order['total_amount'] == 110000, 'incorrect order amount')
        require(seat_status(0) == seat_status(1) == 'reserved', 'reserve not visible')
        other.call('order', status=404, code='ORDER_NOT_FOUND', order_id=oid)
        if args.cgi:
            bad_attempt = str(uuid4())
            fail = buyer.call('pay', 'POST', order_id=oid, attempt_id=bad_attempt, payment_result='failed')
            require(fail['payment']['status'] == 'failed' and fail['order_status'] == 'reserved' and not fail['tickets'], 'failed payment released reserve or issued tickets')
            retry = buyer.call('pay', 'POST', order_id=oid, attempt_id=bad_attempt)
            require(retry['payment']['id'] == fail['payment']['id'] and retry['payment']['status'] == 'failed', 'failed payment replay')
            print('[PASS] declined payment and identical-attempt retry')
        else:
            print('[SKIP] declined payment: use isolated --cgi --write run, not shared Apache config')
        attempt = str(uuid4())
        paid = buyer.call('pay', 'POST', order_id=oid, attempt_id=attempt)
        require(paid['payment']['status'] == 'succeeded' and len(paid['tickets']) == 2, 'payment/issuance failed')
        again = buyer.call('pay', 'POST', order_id=oid, attempt_id=attempt)
        require(again['payment']['id'] == paid['payment']['id'] and
                {t['id'] for t in again['tickets']} == {t['id'] for t in paid['tickets']}, 'duplicate payment/ticket')
        require(seat_status(0) == seat_status(1) == 'sold', 'sale not visible')
        returned, valid = sorted(paid['tickets'], key=lambda t: seats.index(t['seat_id']))
        refund = buyer.call('refund', 'POST', ticket_id=returned['id'])
        require(refund['order_status'] == 'partially_refunded' and refund['ticket_status'] == 'cancelled', 'partial refund')
        require(seat_status(0) == 'available', 'refunded seat not available')
        controller.call('validate_ticket', 'POST', status=409, code='TICKET_CANCELLED', ticket_id=returned['id'], session_id=session)
        controller.call('validate_ticket', 'POST', status=409, code='TICKET_SESSION_MISMATCH', ticket_id=valid['id'], session_id=second)
        used = controller.call('validate_ticket', 'POST', ticket_id=valid['id'], session_id=session)
        require(used['status'] == 'used' and used['id'] == valid['id'], 'admission failed')
        require(used['row_number'] == 1 and used['seat_number'] == 2 and used['hall_name'] == suffix, 'admission details')
        controller.call('validate_ticket', 'POST', status=409, code='TICKET_ALREADY_USED', ticket_id=valid['id'], session_id=session)
        buyer.call('refund', 'POST', status=409, code='TICKET_ALREADY_USED', ticket_id=valid['id'])
        print('[PASS] payment, idempotency, partial refund, admission and rejection cases')
        sale = reserve(cashier, [3], customer_id=other.user['id'])
        sale_paid = cashier.call('pay', 'POST', order_id=sale['id'], attempt_id=str(uuid4()))
        full = cashier.call('refund', 'POST', ticket_id=sale_paid['tickets'][0]['id'])
        require(full['order_status'] == 'refunded' and seat_status(3) == 'available', 'cashier full refund')
        require(other.call('order', order_id=sale['id'])['status'] == 'refunded', 'cashier customer ownership')
        buyer.call('order', status=404, code='ORDER_NOT_FOUND', order_id=sale['id'])
        print('[PASS] cashier sale/refund and ownership')
        if not args.legacy:
            buyer.logout()
            buyer.login('buyer')
            restored = next(o for o in order_ids(buyer) if o['id'] == oid)
            require(restored['status'] == 'partially_refunded' and {t['status'] for t in restored['tickets']} == {'used', 'cancelled'}, 'history after re-login')
            require(sale['id'] in {o['id'] for o in order_ids(other)}, 'cashier order not visible to customer')
            admin.call('delete_seat', 'POST', status=409, code='OBJECT_IN_USE', seat_id=valid['seat_id'])
            admin.call('update_seat', 'POST', status=409, code='OBJECT_IN_USE', seat_id=valid['seat_id'], row_number=2, seat_number=2, seat_type='standard')
            admin.call('delete_hall', 'POST', status=409, code='OBJECT_IN_USE', hall_id=hall)
            admin.call('delete_session', 'POST', status=409, code='OBJECT_IN_USE', session_id=session)
            admin.call('delete_film', 'POST', status=409, code='OBJECT_IN_USE', film_id=film)
            disposable_film = admin.call('save_film', 'POST', title=suffix+'-DELETE', genre='Test', duration_minutes=90, age_rating=12)['id']
            require(admin.call('delete_session', 'POST', session_id=second)['id'] == second, 'delete session')
            require(admin.call('delete_film', 'POST', film_id=disposable_film)['id'] == disposable_film, 'delete film')
            last_operation_day = datetime.now(timezone.utc).astimezone(ZoneInfo('Europe/Moscow')).date().isoformat()
            summary = report(admin, today, last_operation_day, hall)
            require(summary['capacity'] == 0 and summary['sales_amount'] == 165000 and summary['refund_amount'] == 110000,
                    'reports: operation-date semantics not met')
            summary = report(admin, today, end, hall)
            require(summary['session_count'] == 1 and summary['sold_seats'] == 1 and summary['net_revenue'] == 55000, 'reports: final fixture totals')
            print('[PASS] restored history, protected deletion, operation-date reports')
        elif not args.cgi:
            summary = report(admin, today, end, hall)
            require(summary['sales_amount'] == 165000 and summary['refund_amount'] == 110000, 'reports: legacy totals')
            print('[PASS] legacy session-date report totals')
        if args.expiry:
            # A reserve ends no later than its session. No system-clock or DB mutation.
            soon = (datetime.now(timezone.utc) + timedelta(seconds=20)).replace(microsecond=0)
            expiry_session = admin.call('create_session', 'POST', film_id=film, hall_id=hall,
                                        starts_at=iso(soon), base_price='550.00')['id']
            exp_seat = guest.call('seats', session_id=expiry_session)[0]['id']
            exp = buyer.call('reserve', 'POST', status=201, session_id=expiry_session, seat_ids=exp_seat)
            deadline = datetime.fromisoformat(exp['expires_at'].replace('Z', '+00:00'))
            require(deadline <= soon, 'reserve extends beyond session start')
            time.sleep(max(0, (deadline - datetime.now(timezone.utc)).total_seconds()) + 1.5)
            require(buyer.call('order', order_id=exp['id'])['status'] == 'expired', 'expired order status')
            require(next(s for s in guest.call('seats', session_id=expiry_session) if s['id'] == exp_seat)['status'] == 'available', 'expired reserve still visible')
            buyer.call('pay', 'POST', status=409, code='RESERVATION_EXPIRED', order_id=exp['id'], attempt_id=str(uuid4()))
            print('[PASS] reserve expiration through CGI (session-start boundary)')
        print('[NOTE] Test fixture remains in the DB for audit:', suffix)
    finally:
        for name, client in clients.items():
            if client.user:
                try:
                    client.logout()
                except Exception as exc:
                    print(f'[WARN] logout {name}: {exc}', file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--origin', default=DEFAULT_ORIGIN)
    parser.add_argument('--cgi', help='Absolute CGI binary path; run as www-data with PGSERVICEFILE')
    parser.add_argument('--legacy', action='store_true', help='Skip endpoints waiting for DBA migration')
    parser.add_argument('--write', action='store_true', help='Create dedicated persistent IT-* test fixtures')
    parser.add_argument('--expiry', action='store_true', help='Test expiry at session-start boundary (requires --write)')
    args = parser.parse_args()
    if args.expiry and not args.write:
        parser.error('--expiry requires --write')
    args.origin = args.origin.rstrip('/')
    origin = urlsplit(args.origin)
    if origin.scheme != 'https' or not origin.netloc or origin.path or origin.query or origin.fragment:
        parser.error('origin must be an HTTPS origin without path')
    if args.cgi:
        args.cgi = str(Path(args.cgi).resolve(strict=True))
    if args.write:
        print('WARNING: --write creates persistent IT-* test data on the lab database.')
    try:
        run(args)
    except (AssertionError, KeyError, ValueError, OSError, subprocess.SubprocessError) as exc:
        print('[FAIL]', exc, file=sys.stderr)
        return 1
    print('[PASS] All selected scenarios passed (see SKIP lines for exclusions).')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
