#!/usr/bin/env bash
set -eu

# Use a separate database so no existing tables or results are overwritten.
test_db="pgflake_benchmark_$$"
createdb "$test_db"
temp_dir=$(mktemp -d)
trap 'dropdb --if-exists "$test_db"; rm -rf "$temp_dir"' EXIT
printf 'generator\tclients\trun\tinserts_per_second\ttable_bytes\tindex_bytes\n' > "$temp_dir/results.tsv"

psql -X -v ON_ERROR_STOP=1 -d "$test_db" -q <<'SQL'
CREATE EXTENSION pgflake;
CREATE TABLE bench_pgflake (id bigint PRIMARY KEY DEFAULT pgflake_generate());
CREATE TABLE bench_identity (id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY);
CREATE TABLE bench_uuidv7 (id uuid PRIMARY KEY DEFAULT uuidv7());
SQL

echo "PostgreSQL: $(psql -X -At -d "$test_db" -c 'SHOW server_version')"
echo 'Each transaction inserts one row; synchronous_commit=off; 2000 transactions per client.'
printf '%-10s %7s %5s %12s %12s %12s\n' 'generator' 'clients' 'run' 'inserts/sec' 'table_bytes' 'index_bytes'

for clients in 1 8; do
    for run in 1 2 3; do
        case "$run" in
            1) generators="pgflake identity uuidv7" ;;
            2) generators="identity uuidv7 pgflake" ;;
            3) generators="uuidv7 pgflake identity" ;;
        esac
        for generator in $generators; do
            table="bench_$generator"
            psql -X -v ON_ERROR_STOP=1 -q -d "$test_db" -c "TRUNCATE $table RESTART IDENTITY" >/dev/null
            output=$(printf 'INSERT INTO %s DEFAULT VALUES;\n' "$table" | \
                PGOPTIONS='-c synchronous_commit=off' LC_ALL=C pgbench -n -M prepared \
                    -c "$clients" -j "$clients" -t 2000 -f - "$test_db")
            tps=$(printf '%s\n' "$output" | sed -n 's/^tps = \([0-9.]*\).*/\1/p')
            [ -n "$tps" ] || { echo 'Could not read pgbench throughput' >&2; exit 1; }
            sizes=$(psql -X -v ON_ERROR_STOP=1 -At -F ' ' -d "$test_db" -c \
                "SELECT pg_relation_size('$table'), pg_indexes_size('$table')")
            printf '%-10s %7s %5s %12s %s\n' "$generator" "$clients" "$run" "$tps" "$sizes"
            read -r table_bytes index_bytes <<< "$sizes"
            printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$generator" "$clients" "$run" "$tps" "$table_bytes" "$index_bytes" >> "$temp_dir/results.tsv"
        done
    done
done

awk 'BEGIN { FS=OFS="\t"; print "clients", "pgflake", "identity", "uuidv7" }
    NR > 1 { sum[$2,$1] += $4; count[$2,$1]++ }
    END { for (i=1; i<=8; i*=8) print i, sum[i,"pgflake"]/count[i,"pgflake"], sum[i,"identity"]/count[i,"identity"], sum[i,"uuidv7"]/count[i,"uuidv7"] }' \
    "$temp_dir/results.tsv" > "$temp_dir/averages.tsv"
gnuplot -e "datafile='$temp_dir/averages.tsv'; outfile='$temp_dir/throughput.png'" scripts/benchmark.gnu
awk 'BEGIN { FS=OFS="\t"; print "scenario", "table_bytes_per_row", "index_bytes_per_row" }
    NR > 1 { key=$2 SUBSEP $1; table[key]+=$5; idx[key]+=$6; count[key]++ }
    END {
        split("pgflake identity uuidv7", names, " ");
        for (clients=1; clients<=8; clients*=8)
            for (i=1; i<=3; i++) {
                key=clients SUBSEP names[i]; rows=clients*2000;
                printf "%s (%d clients)\t%.2f\t%.2f\n", names[i], clients, table[key]/count[key]/rows, idx[key]/count[key]/rows;
            }
    }' "$temp_dir/results.tsv" > "$temp_dir/storage.tsv"
gnuplot -e "datafile='$temp_dir/storage.tsv'; outfile='$temp_dir/storage.png'" scripts/storage.gnu

mkdir -p benchmark-results
mv "$temp_dir/results.tsv" "$temp_dir/averages.tsv" "$temp_dir/throughput.png" "$temp_dir/storage.tsv" "$temp_dir/storage.png" benchmark-results/
echo 'Results: benchmark-results/results.tsv, averages.tsv, throughput.png, storage.tsv, storage.png'
