-- The leaderboard's database (Cloudflare D1). One row for a name in a game: its best score.
CREATE TABLE IF NOT EXISTS scores (
    game  TEXT    NOT NULL,
    name  TEXT    NOT NULL,
    score INTEGER NOT NULL,
    at    INTEGER NOT NULL,             -- seconds since 1970
    PRIMARY KEY (game, name)
) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS best ON scores (game, score DESC, at);
-- names with one of these words in them are refused (capitals, letters only): added by hand, not kept in the repository
CREATE TABLE IF NOT EXISTS blocked (word TEXT PRIMARY KEY) WITHOUT ROWID;
-- how many scores were sent in each hour: over a limit, no more are taken
CREATE TABLE IF NOT EXISTS hours (hour INTEGER PRIMARY KEY, n INTEGER NOT NULL);
