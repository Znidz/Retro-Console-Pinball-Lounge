/*
 * board.h - the online leaderboard (5.0): the end of a game noticed, its score kept until it is sent, what is asked of the server (server/worker.js).
 * A part of app.c. Nothing is sent before the player has set a NAME; then the name, the game and the score, no more.
 *
 * The platform does the sending: app_take_net gives it an address and what to post there, app_net_done takes the answer. A handheld without a network
 * shows app_score_url as a QR code instead.
 *
 * When has a game ended? In all of them the score goes back to 0 as the next game starts, or with the title: that is when the last one counts. A demo
 * plays by itself and scores too (Devil Crash, Battle Pinball): a game counts if its player worked the flippers. A game gone on with from a quick save
 * does not count: it could be tried again from there until all goes well.
 */
#define BOARD_SITE  "https://pinball-scores-7hz.pages.dev"
#define BOARD_KEYS  10                  /* presses of a flipper that make it a player's game */

/* the games' names on the server */
static const char *const BOARD_GAME[APP_GAMES] = { "pokemon", "generations", "robot", "mermaid", "kirby", "gator", "psycho", "devil", NULL, NULL, "battle",
                                                   NULL, NULL, NULL, "rubysapphire" };

/* the check of a score (check in worker.js): FNV-1a */
static uint32_t score_check(const char *game, const char *name, int64_t score)
{
    char s[96];
    uint32_t h = 0x811C9DC5u;
    snprintf(s, sizeof s, "%s|%s|%lld|pinball-lounge", game, name, (long long)score);
    for (const char *p = s; *p; p++) h = (h ^ (uint8_t)*p) * 0x01000193u;
    return h;
}

/* A name as the boards have it (clean in worker.js): capitals, digits, a few signs, 10 at most */
static void name_clean(char *out, size_t size, const char *in)
{
    size_t n = 0;
    for (; *in && n < size - 1; in++) {
        char c = *in >= 'a' && *in <= 'z' ? (char)(*in - 32) : *in;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '!' || c == '-' || (c == ' ' && n && out[n - 1] != ' ')) out[n++] = c;
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

/* a name in an address: what name_clean leaves in it needs no change, but a space */
static void name_in_url(const char *name, char *out, size_t n)
{
    size_t k = 0;
    for (; *name && k + 1 < n; name++) {
        out[k++] = *name == ' ' ? '+' : *name;
    }
    out[k] = 0;
}

static void board_load(MobileApp *a)
{
    char p[600];
    path_of(a, "board.txt", p, sizeof p);
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[80];
    while (fgets(line, sizeof line, f)) {
        int g;
        long long s;
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "name=", 5)) name_clean(a->ui.name, sizeof a->ui.name, line + 5);
        else if (sscanf(line, "%d=%lld", &g, &s) == 2 && g >= 0 && g < APP_GAMES && s > 0) a->unsent[g] = s;
    }
    fclose(f);
}

static void board_save(const MobileApp *a)
{
    char p[600], s[900];
    int n = snprintf(s, sizeof s, "name=%s\n", a->ui.name);
    for (int g = 0; g < APP_GAMES; g++) if (a->unsent[g] > 0) n += snprintf(s + n, sizeof s - (size_t)n, "%d=%lld\n", g, (long long)a->unsent[g]);
    path_of(a, "board.txt", p, sizeof p);
    write_all(p, s, (size_t)n);
}

/* The game being played, kept beside its snapshot */
static void run_save(const MobileApp *a)
{
    char p[600], s[80];
    int n = snprintf(s, sizeof s, "%lld %d %d\n", (long long)a->run.best, a->run.keys, a->run.spoiled);
    game_path(a, a->game, "run.txt", p, sizeof p);
    write_all(p, s, (size_t)n);
}

static void run_load(MobileApp *a, bool resume)
{
    char p[600];
    memset(&a->run, 0, sizeof a->run);
    game_path(a, a->game, "run.txt", p, sizeof p);
    FILE *f = resume ? fopen(p, "r") : NULL;
    if (!f) return;
    long long best;
    int keys, spoiled;
    if (fscanf(f, "%lld %d %d", &best, &keys, &spoiled) == 3) a->run = (ScoreRun){ .best = best, .keys = keys, .spoiled = spoiled != 0 };
    fclose(f);
}

/* The game is over: its score counts, if it is one */
static void run_end(MobileApp *a)
{
    ScoreRun r = a->run;
    memset(&a->run, 0, sizeof a->run);
    if (r.best <= 0 || r.keys < BOARD_KEYS || r.spoiled || !BOARD_GAME[a->game]) return;
    a->ended = r.best;
    if (r.best > a->unsent[a->game]) { a->unsent[a->game] = r.best; board_save(a); }
    a->net_next = 0;                                    /* tried at once, even after one that failed */
    if (!a->ui.name[0] && a->ui.can_board && !a->told) { a->told = true; ui_toast(&a->ui, "Set your NAME in the menu to send scores to the leaderboard", 5); }
}

/* After each frame of the game */
static void run_step(MobileApp *a, uint8_t buttons)
{
    int64_t s = pb_score(a->pb);
    uint8_t flip = buttons & (GBC_LEFT | GBC_A);
    if (a->ui.field && (flip & ~a->run.was) && a->run.keys < 10000) a->run.keys++;
    a->run.was = flip;
    if (s > a->run.best) a->run.best = s;               /* (Psycho Pinball with more players: the best of them) */
    else if (s == 0 && a->run.best > 0) run_end(a);
}

/* NAME chosen */
void app_set_name(MobileApp *a, const char *name)
{
    name_clean(a->ui.name, sizeof a->ui.name, name);
    a->net_next = 0;
    board_save(a);
}

/* What the QR code of a handheld says: the page that sends the best score not sent yet of a game, or, with none, the boards */
void app_score_url(const MobileApp *a, int game, char *out, size_t n)
{
    char name[40];
    const char *g = game >= 0 && game < APP_GAMES ? BOARD_GAME[game] : NULL;
    name_in_url(a->ui.name, name, sizeof name);
    if (g && a->unsent[game] > 0) snprintf(out, n, BOARD_SITE "/add?g=%s&n=%s&s=%lld&k=%08x", g, name, (long long)a->unsent[game], score_check(g, a->ui.name, a->unsent[game]));
    else snprintf(out, n, BOARD_SITE "/%s%s", g ? "#" : "", g ? g : "");
}

/* A handheld's player says that the score of the QR code was sent */
void app_score_sent(MobileApp *a, int game)
{
    a->unsent[game] = 0;
    board_save(a);
}

/* LEADERBOARD chosen: what the page shows until the answer is there */
static void board_open(MobileApp *a)
{
    if (!BOARD_GAME[a->game]) return;
    a->ui.board_open = true;
    a->ui.board_tab = -1;
    a->ui.menu_hot = -1;
    snprintf(a->ui.board, sizeof a->ui.board, "?Asking the leaderboard...");
    a->look = true;
}

/* For the platform: the next thing to ask, if there is one and the last one is done. body: "" to get, else to post as a form */
bool app_take_net(MobileApp *a, char *url, size_t un, char *body, size_t bn)
{
    char name[40];
    if (a->net) return false;
    name_in_url(a->ui.name, name, sizeof name);
    if (a->look && a->pb) {
        a->look = false;
        a->net = NET_LOOK;
        a->net_game = a->game;
        snprintf(url, un, BOARD_SITE "/boards?g=%s&n=%s", BOARD_GAME[a->game], name);
        body[0] = 0;
        return true;
    }
    if (!a->ui.name[0] || a->now < a->net_next) return false;
    for (int g = 0; g < APP_GAMES; g++) {
        if (a->unsent[g] <= 0 || !BOARD_GAME[g]) continue;
        a->net = NET_SEND;
        a->net_game = g;
        a->net_score = a->unsent[g];
        snprintf(url, un, BOARD_SITE "/score");
        snprintf(body, bn, "g=%s&n=%s&s=%lld&k=%08x", BOARD_GAME[g], name, (long long)a->net_score, score_check(BOARD_GAME[g], a->ui.name, a->net_score));
        return true;
    }
    return false;
}

/* The answer: its status (200 done, 400 refused, 0 no answer) and its text */
void app_net_done(MobileApp *a, int status, const char *text)
{
    int what = a->net, g = a->net_game, rank = 0, all = 0;
    long long best = 0;
    a->net = NET_NONE;
    if (what == NET_NONE) return;
    if (what == NET_LOOK) {
        if (status == 200 && text[0] == '#') snprintf(a->ui.board, sizeof a->ui.board, "%s", text);
        else snprintf(a->ui.board, sizeof a->ui.board, "?The leaderboard did not answer. Is the phone online?");
        return;
    }
    if (status != 200 || sscanf(text, "%d %d %lld", &rank, &all, &best) != 3) {
        if (status == 400) {                            /* it will not be taken later either, but under another name */
            char m[120];
            snprintf(m, sizeof m, "Leaderboard: %.80s", text);
            ui_toast(&a->ui, m, 5);
            a->net_next = a->now + 3600;
        } else a->net_next = a->now + 60;
        return;
    }
    if (a->unsent[g] == a->net_score) a->unsent[g] = 0;
    board_save(a);
    char m[120];
    int today = 0;
    const char *t = strstr(text, "today ");
    if (t) today = atoi(t + 6);
    if (rank && best == a->net_score && today == rank) snprintf(m, sizeof m, "%s: number %d today, and of all time!", a->ui.name, rank);
    else if (rank && best == a->net_score) snprintf(m, sizeof m, "%s: number %d today, %d of all time!", a->ui.name, today, rank);
    else if (today) snprintf(m, sizeof m, "%s: number %d today", a->ui.name, today);
    else snprintf(m, sizeof m, "Score sent: not in the first 100 yet");
    ui_toast(&a->ui, m, 4);
}
