FROM postgres:18-bookworm

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential git ca-certificates postgresql-server-dev-18 clangd clang-format bear gnuplot-nox \
    && rm -rf /var/lib/apt/lists/*

COPY Makefile pgflake.c pgflake.control pgflake--0.0.1.sql /tmp/pgflake-build/
RUN make -C /tmp/pgflake-build && make -C /tmp/pgflake-build install \
    && rm -rf /tmp/pgflake-build

CMD ["postgres", "-c", "shared_preload_libraries=pgflake"]
