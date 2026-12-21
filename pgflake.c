#include "postgres.h"

#include "c.h"
#include "common/int.h"
#include "fmgr.h"
#include "miscadmin.h"
#include "storage/ipc.h"
#include "storage/lwlock.h"
#include "storage/shmem.h"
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

typedef struct
{
    slock_t mutex;
    uint64_t last_time;
    uint16_t sequence;
} PgflakeState;

static PgflakeState *state;
static shmem_startup_hook_type previous_startup_hook;
#if PG_VERSION_NUM >= 150000
static shmem_request_hook_type previous_request_hook;

static void pgflake_shmem_request(void)
{
    if (previous_request_hook)
        previous_request_hook();
    RequestAddinShmemSpace(sizeof(PgflakeState));
}
#endif

static void pgflake_shmem_startup(void)
{
    bool found;

    if (previous_startup_hook)
        previous_startup_hook();
    LWLockAcquire(AddinShmemInitLock, LW_EXCLUSIVE);
    state = ShmemInitStruct("pgflake state", sizeof(PgflakeState), &found);
    if (!found)
    {
        SpinLockInit(&state->mutex);
        state->last_time = 0;
        state->sequence = 0;
    }
    LWLockRelease(AddinShmemInitLock);
}

/* SQL functions */
PG_FUNCTION_INFO_V1(pgflake_generate);
PG_FUNCTION_INFO_V1(pgflake_extract_time);
PG_FUNCTION_INFO_V1(pgflake_extract_instance);
PG_FUNCTION_INFO_V1(pgflake_extract_sequence);

void _PG_init(void);
static uint64_t time_get_curr_unix_msec(struct timespec *spec);
static uint64_t generate_id();
Datum pgflake_extract_time(PG_FUNCTION_ARGS);
Datum pgflake_extract_instance(PG_FUNCTION_ARGS);
Datum pgflake_extract_sequence(PG_FUNCTION_ARGS);
Datum pgflake_generate(PG_FUNCTION_ARGS);

static bool check_start_epoch(char **value, void **extra, GucSource source)
{
    char *end;

    errno = 0;
    if (**value < '0' || **value > '9')
        return false;
    strtoull(*value, &end, 10);
    return errno != ERANGE && *end == '\0';
}

static void assign_start_epoch(const char *value, void *extra)
{
    pgflake_start_epoch = strtoull(value, NULL, 10);
}

void _PG_init(void)
{
    DefineCustomIntVariable(
        "pgflake.instance_id",
        "Sets the id of current intance. It must be unique between instances.",
        NULL, &pgflake_instance_id, 1, 1, MAX_INSTANCE_ID, PGC_SUSET, 0, NULL,
        NULL, NULL);

    DefineCustomStringVariable(
        "pgflake.start_epoch", "Sets the start epoch of current intance.", NULL,
        &pgflake_start_epoch_setting, "1314220021721", PGC_SUSET, 0,
        check_start_epoch, assign_start_epoch, NULL);

    if (process_shared_preload_libraries_in_progress)
    {
#if PG_VERSION_NUM >= 150000
        previous_request_hook = shmem_request_hook;
        shmem_request_hook = pgflake_shmem_request;
#else
        RequestAddinShmemSpace(sizeof(PgflakeState));
#endif
        previous_startup_hook = shmem_startup_hook;
        shmem_startup_hook = pgflake_shmem_startup;
    }
}

static uint64_t time_get_curr_unix_msec(struct timespec *spec)
{
    clock_gettime(CLOCK_REALTIME, spec);
    return (uint64_t)(spec->tv_sec * 1000 + spec->tv_nsec / 1000000);
}

static uint64_t generate_id()
{
    uint64_t now, elapsed, id;
    struct timespec spec;

    if (!state)
        ereport(ERROR,
                (errmsg("pgflake must be loaded via shared_preload_libraries"),
                 errhint("Add pgflake to shared_preload_libraries and restart "
                         "PostgreSQL.")));

    for (;;)
    {
        SpinLockAcquire(&state->mutex);
        now = time_get_curr_unix_msec(&spec);

        if (now < pgflake_start_epoch ||
            now - pgflake_start_epoch > TIMESTAMP_MASK)
        {
            SpinLockRelease(&state->mutex);
            ereport(
                ERROR,
                (errmsg(
                    "pgflake timestamp is outside the 41-bit epoch range")));
        }
        elapsed = now - pgflake_start_epoch;

        if (now < state->last_time)
        {
            SpinLockRelease(&state->mutex);
            ereport(
                ERROR,
                (errmsg(
                    "clock moved backwards while generating a pgflake ID")));
        }

        if (now == state->last_time && state->sequence == SEQUENCE_MASK)
        {
            SpinLockRelease(&state->mutex);
            CHECK_FOR_INTERRUPTS();
            /* Wait only until the next millisecond, rounding up to
             * microseconds. */
            pg_usleep((1000000L - spec.tv_nsec % 1000000L + 999L) / 1000L);
            continue;
        }

        state->sequence = now == state->last_time ? state->sequence + 1 : 0;
        state->last_time = now;
        id = (elapsed << TIMESTAMP_SHIFT) |
             ((uint64_t)pgflake_instance_id << INSTANCE_SHIFT) |
             state->sequence;

        SpinLockRelease(&state->mutex);
        return id;
    }
}

Datum pgflake_extract_time(PG_FUNCTION_ARGS)
{
    int64 pgfk_id = PG_GETARG_INT64(0);
    PG_RETURN_INT64((pgfk_id >> TIMESTAMP_SHIFT) & TIMESTAMP_MASK);
}

Datum pgflake_extract_instance(PG_FUNCTION_ARGS)
{
    int64 pgfk_id = PG_GETARG_INT64(0);
    PG_RETURN_INT16((pgfk_id >> INSTANCE_SHIFT) & INSTANCE_MASK);
}

Datum pgflake_extract_sequence(PG_FUNCTION_ARGS)
{
    int64 pgfk_id = PG_GETARG_INT64(0);
    PG_RETURN_INT16(pgfk_id & SEQUENCE_MASK);
}

Datum pgflake_generate(PG_FUNCTION_ARGS)
{
    PG_RETURN_INT64(generate_id());
}
