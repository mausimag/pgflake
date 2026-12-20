#!/usr/bin/env bash
set -eu

test_db="pgflake_concurrency_$$"
createdb "$test_db"
trap 'dropdb --if-exists "$test_db"' EXIT

psql -X -v ON_ERROR_STOP=1 -d "$test_db" -c 'CREATE EXTENSION pgflake; CREATE UNLOGGED TABLE ids (id bigint NOT NULL);' >/dev/null
printf '%s\n' 'INSERT INTO ids VALUES (pgflake_generate());' |
    PGOPTIONS='-c synchronous_commit=off' pgbench -n -c 8 -j 4 -t 10000 -f - "$test_db"
duplicates=$(psql -X -v ON_ERROR_STOP=1 -At -d "$test_db" -c 'SELECT count(*) - count(DISTINCT id) FROM ids;')
echo "Duplicate IDs: $duplicates"
[ "$duplicates" -eq 0 ]
