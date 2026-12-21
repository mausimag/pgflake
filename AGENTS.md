# Project guidance

- pgflake is a PostgreSQL C extension built with PGXS; keep changes compatible with the surrounding code and PostgreSQL APIs.
- Do not create commits unless explicitly requested.
- Use the Dev Container for development; it provides PostgreSQL 18, server headers, build tools and clangd.
- Run `make` and `make install`, then restart PostgreSQL to reload the preloaded library before `make installcheck` when changing the extension. Regression tests use a running PostgreSQL server and create/drop the `contrib_regression` database.
- `make benchmark` creates a temporary database and overwrites generated files in `benchmark-results/`.
- When changing ID generation or configuration, check uniqueness across sessions, ordering, clock handling, sequence rollover, epoch units and PostgreSQL GUC lifetimes; add focused regression coverage.
- Format C code with the repository `.clang-format`; keep `postgres.h` as the first include.
- Preserve existing user changes and never commit generated build artifacts or editor caches.
