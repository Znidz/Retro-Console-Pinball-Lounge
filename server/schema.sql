-- The leaderboard's database (Cloudflare D1). One row for a name in a game and a span of time ("all", "d2026-12-27", "w2026-12-21" its Monday, "m2026-12"):
-- its best score then. Spans that are over are thrown away.
CREATE TABLE IF NOT EXISTS boards (
    game  TEXT    NOT NULL,
    span  TEXT    NOT NULL,
    name  TEXT    NOT NULL,
    score INTEGER NOT NULL,
    at    INTEGER NOT NULL,             -- seconds since 1970
    PRIMARY KEY (game, span, name)
) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS ranks ON boards (game, span, score DESC, at);
-- names with one of these words in them are refused (capitals, letters only): added by hand, not kept in the repository
CREATE TABLE IF NOT EXISTS blocked (word TEXT PRIMARY KEY) WITHOUT ROWID;
-- how many scores were sent in each hour: over a limit, no more are taken
CREATE TABLE IF NOT EXISTS hours (hour INTEGER PRIMARY KEY, n INTEGER NOT NULL);
