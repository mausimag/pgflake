-- Configuration storage remains valid after loading the library and changes
-- made after loading take effect in generated IDs.
SET pgflake.instance_id TO 100;
SET pgflake.start_epoch TO '1719611959';
CREATE EXTENSION IF NOT EXISTS pgflake;
SELECT pgflake_extract_instance(pgflake_generate());
SHOW pgflake.instance_id;
SHOW pgflake.start_epoch;

SET pgflake.instance_id TO 5;

CREATE TABLE simple_test (x bigint, y bigint NOT NULL DEFAULT pgflake_generate());

INSERT INTO simple_test (x) SELECT generate_series(1, 10);

SELECT COUNT(1) FROM simple_test WHERE pgflake_extract_instance(y) = 5;

SELECT pgflake_extract_sequence(y) FROM simple_test LIMIT 1;

DROP TABLE simple_test;

SET pgflake.instance_id TO 101;
SELECT pgflake_extract_instance(pgflake_generate());
SET pgflake.start_epoch TO 'invalid';
SHOW pgflake.start_epoch;

DROP EXTENSION pgflake;
