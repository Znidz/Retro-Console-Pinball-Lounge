/*
 * worker.js - the leaderboard: scores sent by the app, and a page to look at them. Cloudflare Pages with a D1 database (README.md).
 *
 *   GET  /?t=SPAN             the page: the ten best of each game, of today, this week, this month or all time
 *   GET  /boards?g=GAME&n=NAME   all four boards of a game as text, for the app
 *   GET  /add?g=&n=&s=&k=     what the QR code of a handheld opens: the score, and a button to send it (a link alone sends nothing)
 *   POST /score  g n s k      a score. Answers with the name's place in each board; from the page, goes back to it
 *
 * The text of a board: "#SPAN RANK HOWMANY BEST" (RANK 0: not among the first hundred), then a line each, name, tab, score.
 * The answer to a score: "RANK HOWMANY BEST" of all time, then "today RANK week RANK month RANK".
 *
 * Nothing is kept of who sends: no address, no account. `k` only keeps a score from being changed by a slip or for fun; it is no secret (the app's code
 * is public), so a false score can be sent by who wants to, and is taken out by hand.
 */

/* the games, in the page's order: its name, what every score of it is a multiple of, the most its display can show */
const GAMES = {
  pokemon: ["Pokémon Pinball", 10, 999999999990],
  generations: ["Pokémon Generations", 10, 999999999990],
  rubysapphire: ["Pokémon Ruby & Sapphire", 10, 999999999990],
  robot: ["Super Robot Pinball", 1, 999999999],
  mermaid: ["Little Mermaid II", 1, 9999999999],
  kirby: ["Kirby's Pinball Land", 10, 99999990],
  gator: ["Revenge of the 'Gator", 10, 9999990],
  psycho: ["Psycho Pinball", 10, 999999990],
  devil: ["Devil Crash MD", 100, 9999999900],
  battle: ["Battle Pinball", 10, 9999999990],
};
const KEPT = 100;          /* of each game */
const HOURLY = 250;        /* scores taken in an hour, all together: ten writes each, well under the day's free ones, which other sites of the account need too */
const SPANS = { today: "Today", week: "This week", month: "This month", all: "All time" };

const esc = (s) => String(s).replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
const say = (s, status = 200) => new Response(s, { status, headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" } });

/* A name as the boards have it: capitals, digits, a few signs, 10 at most; "" if nothing is left */
export const clean = (n) => String(n ?? "").toUpperCase().replace(/[^A-Z0-9 .!-]/g, "").replace(/ +/g, " ").trim().slice(0, 10).trim();

/* the check of a score: FNV-1a, as score_check in the app (platform/mobile/board.h) */
export function check(g, n, s) {
  let h = 0x811c9dc5;
  for (const c of new TextEncoder().encode(`${g}|${n}|${s}|pinball-lounge`)) h = Math.imul(h ^ c, 0x01000193) >>> 0;
  return h.toString(16).padStart(8, "0");
}

/* the spans of a moment, as the database names them: the day is London's, the week starts on Monday */
export function spans(ms) {
  const day = new Intl.DateTimeFormat("en-CA", { timeZone: "Europe/London", year: "numeric", month: "2-digit", day: "2-digit" }).format(ms);
  const d = new Date(`${day}T00:00:00Z`);
  d.setUTCDate(d.getUTCDate() - (d.getUTCDay() + 6) % 7);
  return { today: `d${day}`, week: `w${d.toISOString().slice(0, 10)}`, month: `m${day.slice(0, 7)}`, all: "all" };
}

/* What was sent, looked at: { g, n, s } or a string that says what is wrong */
function read(p, named = true) {
  const g = p.get("g") ?? "", n = clean(p.get("n")), t = p.get("s") ?? "";
  if (!Object.hasOwn(GAMES, g)) return "No such game";
  if (!/^[1-9][0-9]{0,12}$/.test(t)) return "No such score";
  const s = Number(t), [, step, most] = GAMES[g];
  if (s % step || s > most) return "No such score";
  if (p.get("k") !== check(g, clean(p.get("m") ?? p.get("n")), t)) return "The score did not arrive whole";
  if (named && !n) return "A name is needed";
  return { g, n, s };
}

/* a word that is not wanted, also written with digits */
async function rude(db, n) {
  const plain = n.replace(/[013457!]/g, (c) => ({ 0: "O", 1: "I", 3: "E", 4: "A", 5: "S", 7: "T", "!": "I" })[c]).replace(/[^A-Z]/g, "");
  return !!(await db.prepare("SELECT 1 FROM blocked WHERE instr(?1, word) > 0 OR instr(?2, word) > 0 LIMIT 1").bind(plain, n.replace(/[^A-Z]/g, "")).first());
}

/* the four boards of a game, the first hundred of each: { today: [...], ... } */
async function boards(db, g) {
  const at = spans(Date.now()), names = Object.keys(SPANS);
  const all = await db.batch(names.map((t) => db.prepare("SELECT name, score FROM boards WHERE game = ?1 AND span = ?2 ORDER BY score DESC, at LIMIT ?3").bind(g, at[t], KEPT)));
  return Object.fromEntries(names.map((t, i) => [t, all[i].results]));
}
const place = (rows, n) => (n ? rows.findIndex((r) => r.name === n) + 1 : 0);
const line = (rows, n) => { const i = place(rows, n); return `${i} ${rows.length} ${i ? rows[i - 1].score : 0}`; };

/* A score kept, in each span if it is the name's best there and among the first hundred */
async function keep(db, { g, n, s }) {
  const ms = Date.now(), now = Math.floor(ms / 1000), hour = Math.floor(now / 3600), at = Object.values(spans(ms));
  const h = await db.prepare("INSERT INTO hours (hour, n) VALUES (?1, 1) ON CONFLICT (hour) DO UPDATE SET n = n + 1 RETURNING n").bind(hour).first();
  if (h.n > HOURLY) return "Too many scores just now: try later";
  if (await rude(db, n)) return "Please choose another name";
  await db.batch(at.flatMap((span) => [
    db.prepare("INSERT INTO boards (game, span, name, score, at) VALUES (?1, ?2, ?3, ?4, ?5) " +
      "ON CONFLICT (game, span, name) DO UPDATE SET score = excluded.score, at = excluded.at WHERE excluded.score > boards.score").bind(g, span, n, s, now),
    db.prepare("DELETE FROM boards WHERE game = ?1 AND span = ?2 AND score < (SELECT score FROM boards WHERE game = ?1 AND span = ?2 ORDER BY score DESC, at LIMIT 1 OFFSET ?3)").bind(g, span, KEPT - 1),
  ]));
  if (h.n === 1) await db.batch([
    db.prepare("DELETE FROM hours WHERE hour < ?1").bind(hour),
    db.prepare("DELETE FROM boards WHERE span NOT IN (?1, ?2, ?3, ?4)").bind(...at),
  ]);
  return "";
}

const PAGE = (title, body) => new Response(`<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><meta name="robots" content="noindex"><title>${title}</title><style>
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0;background:#0d1117;color:#e8e6df;font:16px/1.45 ui-monospace,Menlo,Consolas,monospace;padding:24px 16px 48px}
main{max-width:1060px;margin:0 auto}h1{color:#f5c04a;font-size:1.35rem;margin:0 0 4px}p{color:#9aa3b2;margin:0 0 22px;max-width:62ch}a{color:#f5c04a}
nav{display:flex;flex-wrap:wrap;gap:8px;margin:0 0 18px}nav a{padding:8px 14px;border:1px solid #333d4d;border-radius:8px;text-decoration:none;color:#c9d1dc}
nav a[aria-current]{background:#f5c04a;border-color:#f5c04a;color:#1a1300;font-weight:700}
.all{display:grid;grid-template-columns:repeat(auto-fill,minmax(290px,1fr));gap:16px}
section{background:#161c26;border:1px solid #333d4d;border-radius:10px;padding:12px 14px;scroll-margin:12px}section:target{border-color:#f5c04a}
h2{font-size:1rem;margin:0 0 8px;color:#f5c04a;font-weight:600}table{width:100%;border-collapse:collapse}td{padding:3px 0;white-space:nowrap}
td:first-child{color:#7d8797;width:2.4em}td:last-child{text-align:right;font-variant-numeric:tabular-nums}tr:first-child td{color:#fff}
.none{color:#7d8797;margin:0}form{background:#161c26;border:1px solid #333d4d;border-radius:10px;padding:18px;max-width:400px}
.big{font-size:2rem;color:#fff;margin:4px 0 16px;font-variant-numeric:tabular-nums}label{display:block;color:#9aa3b2;margin-bottom:6px}
input{width:100%;font:inherit;font-size:1.2rem;padding:10px;background:#0d1117;color:#fff;border:1px solid #4a5568;border-radius:8px;text-transform:uppercase}
button{margin-top:14px;width:100%;font:inherit;font-weight:700;padding:13px;border:0;border-radius:8px;background:#f5c04a;color:#1a1300;cursor:pointer}
</style></head><body><main>${body}</main></body></html>`, { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store",
  "content-security-policy": "default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; base-uri 'none'; frame-ancestors 'none'", "referrer-policy": "no-referrer" } });
const wrong = (text) => PAGE("Pinball Lounge", `<h1>Retro Console Pinball Lounge</h1><p>${esc(text)}.</p><p><a href="/">The leaderboards</a></p>`);

/* The boards of a span; none asked for: the shortest that has a score */
async function home(db, asked) {
  const at = spans(Date.now()), names = Object.keys(SPANS);
  let t = Object.hasOwn(SPANS, asked) ? asked : "";
  if (!t) {
    const some = new Set((await db.prepare("SELECT DISTINCT span FROM boards").all()).results.map((r) => r.span));
    t = names.find((k) => some.has(at[k])) ?? "all";
  }
  const rows = (await db.prepare("SELECT game, name, score FROM (SELECT game, name, score, row_number() OVER (PARTITION BY game ORDER BY score DESC, at) AS r FROM boards WHERE span = ?1) " +
    "WHERE r <= 10 ORDER BY game, r").bind(at[t]).all()).results;
  return PAGE("Pinball Lounge: the leaderboards", `<h1>Retro Console Pinball Lounge</h1>
<p>The best scores sent by players. Set a NAME in the app's menu to be here.</p><nav>` + names.map((k) => `<a href="/?t=${k}"${k === t ? ' aria-current="page"' : ""}>${SPANS[k]}</a>`).join("") +
    `</nav><div class="all">` + Object.entries(GAMES).map(([g, [title]]) => {
    const l = rows.filter((r) => r.game === g);
    return `<section id="${g}"><h2>${esc(title)}</h2>` + (l.length ? `<table>` + l.map((r, i) =>
      `<tr><td>${i + 1}</td><td>${esc(r.name)}</td><td>${r.score.toLocaleString("en-GB")}</td></tr>`).join("") + `</table>` : `<p class="none">No scores yet</p>`) + `</section>`;
  }).join("") + `</div>`);
}

/* The page of a handheld's QR code */
function add(p) {
  const v = read(p, false);
  if (typeof v === "string") return wrong(v);
  return PAGE("Send your score", `<h1>${esc(GAMES[v.g][0])}</h1><p>Send this score to the leaderboard?</p>
<form method="post" action="/score"><div class="big">${v.s.toLocaleString("en-GB")}</div><label for="n">Name, up to 10 characters. Everyone can see it.</label>
<input id="n" name="n" maxlength="10" required autocomplete="off" value="${esc(v.n)}"><input type="hidden" name="m" value="${esc(v.n)}"><input type="hidden" name="g" value="${v.g}">
<input type="hidden" name="s" value="${v.s}"><input type="hidden" name="k" value="${esc(p.get("k"))}"><input type="hidden" name="page" value="1"><button>SEND</button></form>`);
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url), db = env.DB;
    try {
      if (request.method === "POST" && url.pathname === "/score") {
        if (Number(request.headers.get("content-length") ?? 0) > 1000) return say("Too long", 413);
        const p = new URLSearchParams((await request.text()).slice(0, 1000)), page = p.get("page") === "1";
        const v = read(p), bad = typeof v === "string" ? v : await keep(db, v);
        if (bad) return page ? wrong(bad) : say(bad, 400);
        if (page) return Response.redirect(`${url.origin}/?t=today#${v.g}`, 303);
        const b = await boards(db, v.g);
        return say(`${line(b.all, v.n)}\n` + ["today", "week", "month"].map((t) => `${t} ${place(b[t], v.n)}`).join(" ") + "\n");
      }
      if (request.method !== "GET") return say("No", 405);
      if (url.pathname === "/") return await home(db, url.searchParams.get("t"));
      if (url.pathname === "/add") return add(url.searchParams);
      if (url.pathname === "/boards" || url.pathname === "/top") {        /* (/top: version 5.0 of the app, all time only) */
        const g = url.searchParams.get("g") ?? "", n = clean(url.searchParams.get("n"));
        if (!Object.hasOwn(GAMES, g)) return say("No such game", 400);
        const b = await boards(db, g), ten = (l) => l.slice(0, 10).map((r) => `${r.name}\t${r.score}\n`).join("");
        return say(url.pathname === "/top" ? `${line(b.all, n)}\n${ten(b.all)}` : Object.keys(SPANS).map((t) => `#${t} ${line(b[t], n)}\n${ten(b[t])}`).join(""));
      }
      return say("Nothing here", 404);
    } catch (e) {
      console.error(e);
      return say("The leaderboard is not answering", 503);
    }
  },
};
