# The leaderboard's server

`worker.js` runs on Cloudflare Pages (free plan), with a D1 database, at <https://pinball-scores-7hz.pages.dev>. The app's side of it is `platform/mobile/board.h`.

**What is kept:** a name (chosen by the player, 10 characters), the game, the score, when it came. No address, no account, nothing about the phone. The best score of a name in a game, today, this week, this month and of all time, and the best hundred of each. The day is London's; the week starts on Monday; a score counts when it arrives.

**What it does not do:** prove that a score was played. The app's code is public, so its check (`k`) only stops slips and idle changes. A score that cannot be is refused; the others are taken out by hand.

## Taking out a score, blocking a word

In Cloudflare: Storage & databases, D1, `pinball-scores`, Console:

```sql
SELECT * FROM boards WHERE game = 'kirby' ORDER BY span, score DESC;
DELETE FROM boards WHERE game = 'kirby' AND name = 'SOMEONE';
INSERT INTO blocked VALUES ('WORD');      -- capitals, letters only: refused inside any name
```

## Setting up another one (a fork needs its own)

1. A D1 database: `npx wrangler d1 create NAME`, then `npx wrangler d1 execute NAME --remote --file=schema.sql`.
2. A Pages project whose only file is `worker.js`, named `_worker.js`, with that database bound as `DB`.
3. Its address in `BOARD_SITE` (`platform/mobile/board.h`).

## Limits

250 scores an hour, all together, so that the free plan's writes of the day are not used up: the account's other sites need them too.
