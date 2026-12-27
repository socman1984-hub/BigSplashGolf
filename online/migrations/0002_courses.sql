-- A course's name, readable (the rest of it is locked in data), to see which courses people build. Only
-- courses have one. A course's key is its place on the map: "way/326388023", OpenStreetMap's number.
ALTER TABLE items ADD COLUMN name TEXT;
