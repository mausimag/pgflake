MODULE_big = pgflake

PG_CPPFLAGS = --std=c99
OBJS = pgflake.o

EXTENSION = pgflake
DATA = pgflake--0.0.2.sql \
       pgflake--0.0.1--0.0.2.sql
PGFILEDESC = "pgflake - generate unique ID numbers"

REGRESS = check_dups parsers sortable

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
	PG_CPPFLAGS += -I/usr/local/include
endif

PG_CONFIG = pg_config
PGXS := $(shell $(PG_CONFIG) --pgxs)
include $(PGXS)

.PHONY: test-concurrency
test-concurrency:
	./scripts/test_concurrency.sh

.PHONY: benchmark
benchmark:
	./scripts/benchmark.sh
