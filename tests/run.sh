#!/bin/bash
# Builds and runs all tests. If PostgreSQL, PgBouncer and MariaDB are installed, it starts its own small servers in a
# temporary folder for the database tests, otherwise those are skipped. Don't run it as root, PostgreSQL refuses that.
set -eu
cd "$(dirname "$0")"
python3 check_i18n.py
jobs=$(( ($(nproc) + 1) / 2 ))
(cd .. && qmake6 && make -j"$jobs" QMAKE_CXXFLAGS_WARN_ON=-w) > /dev/null & # some tests start the program itself
app=$!
qmake6 tests.pro > /dev/null
make -j"$jobs" > /dev/null 2> build.log || { cat build.log; exit 1; }
rm -f build.log
wait "$app"
export PATH="$PATH:/usr/sbin:$(ls -d /usr/lib/postgresql/*/bin 2>/dev/null | tail -1)"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM-offscreen}"
tmp=$(mktemp -d /tmp/snuffle-tests.XXXXXX)
maria=
stop() {
    [ -z "$maria" ] || kill "$maria" 2>/dev/null || true
    [ ! -f "$tmp/bouncer.pid" ] || kill "$(cat "$tmp/bouncer.pid")" 2>/dev/null || true
    [ ! -d "$tmp/pg" ] || pg_ctl -D "$tmp/pg" -m immediate stop > /dev/null 2>&1 || true
    wait
    rm -rf "$tmp"
}
trap stop EXIT

has() { command -v "$1" > /dev/null; }
if has initdb && has pgbouncer; then
    initdb -D "$tmp/pg" -U tester -A trust > "$tmp/pg.log"
    pg_ctl -D "$tmp/pg" -o "-k $tmp -p 54329 -c listen_addresses=''" -l "$tmp/pg.log" -w start > /dev/null
    sql() { psql -q -v ON_ERROR_STOP=1 -h "$tmp" -p 54329 -U tester "$@"; }
    sql postgres <<'SQL'
create table kunden(id int primary key, name text, notiz text);
insert into kunden select i, 'Kunde ' || i, case when i % 2 = 0 then '' end from generate_series(1, 450) i;
create table "Seltsamer ""Name"""(x int);
create table rechnungen(id int, betrag numeric);
create database rw;
create database refs;
SQL
    sql refs -c "create table a(id serial primary key, name text not null)" -c "create table b(a_id int references a(id), n int)"
    sql rw -c "create table notizen(id serial primary key, titel text not null, am date default '2026-01-02', j jsonb)"
    cat > "$tmp/bouncer.ini" <<INI
[databases]
* = host=$tmp port=54329 user=tester
[pgbouncer]
listen_addr = 127.0.0.1
listen_port = 54330
auth_type = any
pool_mode = transaction
unix_socket_dir =
logfile = $tmp/bouncer.log
pidfile = $tmp/bouncer.pid
INI
    pgbouncer -q -d "$tmp/bouncer.ini"
    export SNUFFLE_PGSOCK="$tmp"
fi

if has mariadbd && has mariadb-install-db; then
    mariadb-install-db --no-defaults --datadir="$tmp/maria" --auth-root-authentication-method=normal --skip-test-db > "$tmp/maria.log" 2>&1
    mariadbd --no-defaults --datadir="$tmp/maria" --socket="$tmp/maria.sock" --port=54331 --bind-address=127.0.0.1 --character-set-server=utf8mb4 --pid-file="$tmp/maria.pid" >> "$tmp/maria.log" 2>&1 &
    maria=$!
    for _ in $(seq 100); do [ -S "$tmp/maria.sock" ] && break; sleep .1; done
    mariadb --no-defaults -S "$tmp/maria.sock" -u root <<'SQL'
create database laden;
create user 't'@'%' identified by 'p@ss:w/rt';
grant all on laden.* to 't'@'%';
create table laden.ware(id int auto_increment primary key, name varchar(80) not null, preis decimal(8,2), bild blob);
create database refs;
grant all on refs.* to 't'@'%';
create table refs.a(id int primary key, name varchar(9) not null default 'x');
create table refs.b(a_id int, constraint foreign key (a_id) references refs.a(id));
insert into laden.ware(name, preis, bild) select concat('Ware ', seq), seq / 2, x'00ff' from laden.seq_1_to_300;
SQL
    export SNUFFLE_MYSQL=54331
fi

# Every test gets a process and a home folder of its own, several at a time. Name some to run only those.
[ $# -gt 0 ] || set -- $(./test -functions 2>/dev/null | sed -n 's/()$//p')
mkdir "$tmp/out"
export tmp
printf '%s\n' "$@" | xargs -P "$jobs" -I{} sh -c 'timeout 120 ./test "$1" > "$tmp/out/$1" 2>&1 || echo "$1" >> "$tmp/failed"' _ {} || true
grep -hE '^(PASS|SKIP|FAIL)' "$tmp"/out/* | grep -v 'TestCase()' || true
if [ -f "$tmp/failed" ]; then
    while read -r t; do echo "--- $t"; tail -40 "$tmp/out/$t"; done < "$tmp/failed"
    echo "Failed: $(tr '\n' ' ' < "$tmp/failed")"
    exit 1
fi
echo "All tests passed or skipped."
