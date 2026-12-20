CREATE EXTENSION IF NOT EXISTS pgflake;

-- Check ordering within one session; rollover depends on generation speed.
CREATE TEMP TABLE sortable_test (x bigint, y bigint NOT NULL DEFAULT pgflake_generate());
INSERT INTO sortable_test (x) SELECT generate_series(1, 100000);
SELECT EXISTS (
    SELECT 1 FROM (
        SELECT y, lag(y) OVER (ORDER BY x) AS previous_id
        FROM sortable_test
    ) ids
    WHERE y <= previous_id
) AS out_of_order;

DROP TABLE sortable_test;
DROP EXTENSION pgflake;
