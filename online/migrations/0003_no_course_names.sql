-- No course is named here any more: a round's and a course's keys are scrambled, and a round's result has a
-- number for its course (README.md). What was sent before is taken out, readable as it was: the game sends it
-- all again from the PC, as it is now.
DELETE FROM round_results;
DELETE FROM items WHERE kind IN ('round', 'course');
ALTER TABLE items DROP COLUMN name;
ALTER TABLE round_results DROP COLUMN course_name;
