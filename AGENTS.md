# Project guidance

- pgflake is a PostgreSQL C extension built with PGXS; keep changes compatible with the surrounding code and PostgreSQL APIs.
- Do not create commits unless explicitly requested.
- Use the Dev Container for development; it provides PostgreSQL 18, server headers, build tools and clangd.
- Run `make` and `make install` before `make installcheck` when changing the extension. Regression tests use a running PostgreSQL server and create/drop the `contrib_regression` database.
- `make perf` creates a temporary database and writes `scripts/plot.tsv` and `scripts/out.png`; avoid overwriting existing user changes to those files.
- When changing ID generation or configuration, check uniqueness across sessions, ordering, clock handling, sequence rollover, epoch units and PostgreSQL GUC lifetimes; add focused regression coverage.
- Preserve existing user changes and never commit generated build artifacts or editor caches.
