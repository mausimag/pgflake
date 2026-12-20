#include "postgres.h"

#include "c.h"
#include "common/int.h"
#include "fmgr.h"
#include "storage/spin.h"
#include "utils/guc.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdlib.h>
#include <time.h>

#define TIMESTAMP_BITS 41L
#define INSTANCE_BITS 10L
#define SEQUENCE_BITS 12L

#define MAX_INSTANCE_ID ((1L << INSTANCE_BITS) - 1L)

#define INSTANCE_SHIFT SEQUENCE_BITS
#define TIMESTAMP_SHIFT (SEQUENCE_BITS + INSTANCE_BITS)

#define SEQUENCE_MASK ((1L << SEQUENCE_BITS) - 1L)
#define INSTANCE_MASK ((1L << INSTANCE_BITS) - 1L)
#define TIMESTAMP_MASK ((1L << TIMESTAMP_BITS) - 1L)

/* declarations for dynamic loading */
PG_MODULE_MAGIC;

static int pgflake_instance_id;      /* Postgres instance # */
static uint64_t pgflake_start_epoch; /* Epoch start time */
static char *pgflake_start_epoch_setting;

static uint64_t last_time = 0L;
static uint16_t sequence = 0L;
static slock_t mutex;

/* SQL functions */
PG_FUNCTION_INFO_V1(pgflake_generate);
PG_FUNCTION_INFO_V1(pgflake_extract_time);
PG_FUNCTION_INFO_V1(pgflake_extract_instance);
PG_FUNCTION_INFO_V1(pgflake_extract_sequence);

void _PG_init(void);
static uint64_t time_get_curr_unix_msec();
static uint64_t wait_time(uint64_t last_time);
static uint64_t generate_id();
Datum pgflake_extract_time(PG_FUNCTION_ARGS);
Datum pgflake_extract_instance(PG_FUNCTION_ARGS);
Datum pgflake_extract_sequence(PG_FUNCTION_ARGS);
Datum pgflake_generate(PG_FUNCTION_ARGS);

static bool check_start_epoch(char **value, void **extra, GucSource source) {
  char *end;

  errno = 0;
  if (**value < '0' || **value > '9')
    return false;
  strtoull(*value, &end, 10);
  return errno != ERANGE && *end == '\0';
}

static void assign_start_epoch(const char *value, void *extra) {
  pgflake_start_epoch = strtoull(value, NULL, 10);
}

void _PG_init(void) {

  DefineCustomIntVariable(
      "pgflake.instance_id",
      "Sets the id of current intance. It must be unique between instances.",
      NULL, &pgflake_instance_id, 1, 1, MAX_INSTANCE_ID, PGC_SUSET, 0, NULL,
      NULL, NULL);

  DefineCustomStringVariable(
      "pgflake.start_epoch", "Sets the start epoch of current intance.", NULL,
      &pgflake_start_epoch_setting, "1314220021721", PGC_SUSET, 0,
      check_start_epoch, assign_start_epoch, NULL);

  SpinLockInit(&mutex);
}

static uint64_t time_get_curr_unix_msec() {
  struct timespec spec;
  clock_gettime(CLOCK_REALTIME, &spec);
  return (uint64_t)(spec.tv_sec * 1000 + spec.tv_nsec / 1000000);
}

static uint64_t generate_id() {
  uint64_t curr_time = 0;

  SpinLockAcquire(&mutex);

  curr_time = time_get_curr_unix_msec() - pgflake_start_epoch;

  if (last_time == curr_time) {
    sequence = (sequence + 1) & SEQUENCE_MASK;

    if (sequence == 0) {
      while (curr_time <= last_time) {
        curr_time = time_get_curr_unix_msec() - pgflake_start_epoch;
      }
    }
  } else
    sequence = 0;

  last_time = curr_time;

  SpinLockRelease(&mutex);

  return (curr_time << TIMESTAMP_SHIFT) |
         ((uint64_t)pgflake_instance_id << INSTANCE_SHIFT) | sequence;
}

Datum pgflake_extract_time(PG_FUNCTION_ARGS) {
  int64 pgfk_id = PG_GETARG_INT64(0);
  PG_RETURN_INT64((pgfk_id >> TIMESTAMP_SHIFT) & TIMESTAMP_MASK);
}

Datum pgflake_extract_instance(PG_FUNCTION_ARGS) {
  int64 pgfk_id = PG_GETARG_INT64(0);
  PG_RETURN_INT16((pgfk_id >> INSTANCE_SHIFT) & INSTANCE_MASK);
}

Datum pgflake_extract_sequence(PG_FUNCTION_ARGS) {
  int64 pgfk_id = PG_GETARG_INT64(0);
  PG_RETURN_INT16(pgfk_id & SEQUENCE_MASK);
}

Datum pgflake_generate(PG_FUNCTION_ARGS) { PG_RETURN_INT64(generate_id()); }
