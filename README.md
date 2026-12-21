## PostgreSQL Snowflake Extension

A snowflake algorithm implemented as a Postgres Extension. It uses time as the first component and remains sortable. IDs are 64 bits, half the size of a UUID.

### Solution

The ID is composed of:

- Time - 41 bits (millisecond precision with a custom epoch gives us 69 years)
- Instance ID - 10 bits - gives us up to 1024 postgres instances
- Sequence number - 12 bits - rolls over every 4096 per machine (with protection to avoid rollover in the same ms)

### System Clock Dependency

Synchronize system clocks using NTP. If the clock moves backwards while the server is running, pgflake rejects ID generation until time catches up. Shared generator state is reset on restart, so uniqueness across restarts depends on the clock and instance configuration.

## Building from Source

- PostgreSQL 18 with matching server development headers (for example, `postgresql-server-dev-18`). PostgreSQL 18 is the version tested in the development container. Other versions have not yet been validated.
- C compiler (e.g., GCC or Clang)

```bash
git clone https://github.com/mausimag/pgflake.git
cd pgflake
make
sudo make install
```

## Configuring

Add `pgflake` to `shared_preload_libraries` in `postgresql.conf` and restart
PostgreSQL before using the extension. Preserve any other preloaded libraries.

```conf
shared_preload_libraries = 'pgflake'
```

All sessions generating IDs in an instance must use the same epoch and instance
ID; use a distinct instance ID for every generator.

Configure the following parameters:

    pgflake.instance_id: Sets the ID of the current instance. It must be unique between instances.

    pgflake.start_epoch: Sets the start epoch in Unix milliseconds.

## Using pgflake

To activate the extension, in a database you can simply do:

    CREATE EXTENSION IF NOT EXISTS pgflake;

Create one table:

    CREATE TABLE ttest (
        x bigint, 
        y bigint NOT NULL DEFAULT pgflake_generate()
    );

Now insert some data:

    INSERT INTO ttest (x) VALUES (generate_series(1, 5));

Check generated IDs:

    SELECT * FROM ttest;
      x |          y
    ----+---------------------
      1 | 1231425388031266816
      2 | 1231425388610080768
      3 | 1231425388626857984
      4 | 1231425388631052288
      5 | 1231425388635246592
    (5 rows)

You can use the following functions to extract information from an ID:

    SELECT 
      x,
      y,
      pgflake_extract_time(y) as t, -- returns milliseconds elapsed since start_epoch
      pgflake_extract_instance(y) as i, -- returns instance number
      pgflake_extract_sequence(y) as s -- returns the sequence number
    FROM ttest;

## Benchmark

The charts below are a snapshot from a PostgreSQL 18 development container.
They compare individual inserts into tables with a primary key, using one or
eight concurrent clients and three repetitions. `synchronous_commit=off` was
used for all cases. Results depend on hardware, configuration, workload and
measurement noise; they are not a production performance guarantee.

![Insert throughput](docs/benchmark/throughput.png)

Throughput is the average inserts per second. Higher is better. The benchmark
includes client and SQL overhead, table writes and primary key index maintenance.

![Table and index storage per row](docs/benchmark/storage.png)

Storage shows the average bytes per inserted row for the table and primary key
index, including PostgreSQL page overhead. The one-client runs insert 2,000
rows and the eight-client runs insert 16,000, so compare generators within the
same group. pgflake and identity use an 8-byte `bigint`; UUIDv7 uses 16 bytes.
The total table and index sizes are not necessarily twice as large.

- **pgflake** uses compact, time-ordered IDs with an instance identifier. It
  requires a preloaded extension, coordinated instance IDs and consistent epoch
  settings across generators. Its IDs expose timing information and are not
  secret.
- **Identity** is built into PostgreSQL and uses an implicit sequence. It
  coordinates concurrent sessions in one database, but independent instances
  need separate ranges or another coordination strategy. Values are generally
  predictable.
- **UUIDv7** is a standard, time-ordered 128-bit identifier with native generation
  in PostgreSQL 18+. It avoids coordinating instance IDs at the cost of a larger
  key. Generated UUIDs have a very low probability of collision, not a guarantee.

None of these IDs replaces authorization checks. To reproduce the charts and
see individual results, run `make benchmark` in the development container.

## References

- https://instagram-engineering.com/sharding-ids-at-instagram-1cf5a71e5a5c
- https://medium.com/pinterest-engineering/sharding-pinterest-how-we-scaled-our-mysql-fleet-3f341e96ca6f

## Development with a Dev Container

Install Docker or Podman and open this repository in a Dev Container with a
compatible editor, such as Zed or VS Code. The container includes PostgreSQL 18,
its server headers, build tools, and clangd. The initial build generates
`compile_commands.json` so the editor can find PostgreSQL's headers.

In the container terminal, run:

```bash
make
make install
# Restart PostgreSQL after changing the C library, then:
make installcheck
psql -h localhost -U postgres -c 'CREATE EXTENSION pgflake;'
```

The development database password is `dev`. To regenerate the compilation
commands after changing build flags, run `make clean && bear -- make`.
The database is for local development and lives in the container.

Run `make test-concurrency` to check for duplicate IDs across eight concurrent
connections. It creates and removes a temporary database, and exits with an
error if it finds duplicates. A passing run does not prove duplicates are
impossible.

The Dev Container preloads pgflake. After `make install`, restart the container
to load the updated library before running tests.

### Concurrent benchmark

Run `make benchmark` with PostgreSQL 18 or later to compare pgflake, bigint
identity, and UUIDv7. It creates a temporary database and runs three repetitions
with one and eight clients. Each client inserts 2,000 rows as individual
transactions into an equivalent table with a primary key. The generator order
rotates between repetitions. The output shows
inserts per second and table and index sizes in bytes. It uses
`synchronous_commit=off` for every case to focus on generator and index costs;
the throughput is not a durability benchmark. Each run starts with an empty
table. Results can vary with the machine and workload, and each generator has
different uniqueness and operational properties. The command writes result
files in `benchmark-results/`: individual runs in `results.tsv`, averages in
`averages.tsv`, a throughput chart in `throughput.png`, and table and index
storage per row in `storage.tsv` and `storage.png`. Sizes reflect physical
PostgreSQL pages, including overhead, averaged across runs. Running it again
replaces those generated files.
