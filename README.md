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

## Upgrading

After installing the new version, run this in each database using pgflake:

```sql
ALTER EXTENSION pgflake UPDATE;
```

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

## Benchmark

These charts are a snapshot from a PostgreSQL 18 development container. Results
vary with hardware, configuration, workload, and measurement noise. They are
not a production performance guarantee.

![Insert throughput](docs/benchmark/throughput.png)

Throughput shows average inserts per second. Higher is better.

![Table and index storage per row](docs/benchmark/storage.png)

Storage shows the average table and primary key index size per row, including
PostgreSQL page overhead. Compare generators within the same client group.
Run `make benchmark` to reproduce both charts. The methodology and output files
are defined in [scripts/benchmark.sh](scripts/benchmark.sh).

- **pgflake** generates compact, time-ordered 64-bit IDs with an instance ID.
  It requires preloading and consistent instance and epoch configuration. IDs
  expose timing information and are not secret.
- **Identity** uses a built-in sequence and coordinates concurrent sessions in
  one database. Independent instances need separate ranges or coordination.
  Values are generally predictable.
- **UUIDv7** is a standard, time-ordered 128-bit ID, generated natively in
  PostgreSQL 18+. It avoids instance ID coordination but uses more space.
  Collisions are very unlikely, not impossible.

None of these IDs replaces authorization checks.

## References

- https://instagram-engineering.com/sharding-ids-at-instagram-1cf5a71e5a5c
- https://medium.com/pinterest-engineering/sharding-pinterest-how-we-scaled-our-mysql-fleet-3f341e96ca6f
