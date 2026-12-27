/*
 * crew.h - a few jobs of a frame done at once: the calling thread and two others (three: crew_open3).
 *
 *   crew_open(&c, fn)            the threads (none, if the system gives none: the caller then does it all)
 *   crew_job(&c, job)            before crew_start, for each
 *   crew_start(&c)               they begin; the caller does its own work meanwhile
 *   crew_finish(&c)              the caller helps with those left, and waits for all
 *   crew_close(&c)
 *
 * The echoes run on it (sntall.c, mdecho.c, 4.3 kirby.c, mermaid.c): other machines beside the one played. On Windows, no threads: the caller
 * does it all.
 */
#ifndef CREW_H
#define CREW_H
#include <stdbool.h>

#define CREW_JOBS 8

#ifdef _WIN32
typedef struct { void (*fn)(void *job); void *job[CREW_JOBS]; int n; bool open; } Crew;
static inline void crew_open(Crew *c, void (*fn)(void *)) { c->fn = fn; c->open = true; }
static inline void crew_open3(Crew *c, void (*fn)(void *)) { crew_open(c, fn); }
static inline void crew_job(Crew *c, void *job) { if (c->n < CREW_JOBS) c->job[c->n++] = job; }
/* The jobs given with crew_job begin; the caller goes on with its own work */
static inline void crew_start(Crew *c) { (void)c; }
/* Helps with the jobs left, then waits for the last one. false: there was none */
static inline bool crew_finish(Crew *c) { int n = c->n; for (int i = 0; i < n; i++) c->fn(c->job[i]); c->n = 0; return n > 0; }
/* The threads end */
static inline void crew_close(Crew *c) { c->open = false; }
#else
#include <pthread.h>

typedef struct {
    void (*fn)(void *job);
    pthread_t th[3];
    int threads;
    pthread_mutex_t m;
    pthread_cond_t go, done;
    void *job[CREW_JOBS];
    int n;                          /* put for the next start (the caller's own) */
    int jobs, next, left;
    bool quit, open;
} Crew;

/* Takes jobs one after the other until there are none; the threads then wait for more, the caller goes back */
static inline void crew_work(Crew *c, bool wait)
{
    pthread_mutex_lock(&c->m);
    for (;;) {
        while (wait && !c->quit && c->next >= c->jobs) pthread_cond_wait(&c->go, &c->m);
        if (c->quit || c->next >= c->jobs) break;
        void *j = c->job[c->next++];
        pthread_mutex_unlock(&c->m);
        c->fn(j);
        pthread_mutex_lock(&c->m);
        if (--c->left == 0) pthread_cond_signal(&c->done);
    }
    pthread_mutex_unlock(&c->m);
}

static void *crew_thread(void *arg) { crew_work((Crew *)arg, true); return NULL; }

/* `most` threads that will run `fn` on each job */
static inline void crew_open_n(Crew *c, void (*fn)(void *), int most)
{
    c->fn = fn;
    pthread_mutex_init(&c->m, NULL);
    pthread_cond_init(&c->go, NULL);
    pthread_cond_init(&c->done, NULL);
    c->open = true;
    while (c->threads < most && pthread_create(&c->th[c->threads], NULL, crew_thread, c) == 0) c->threads++;
}
static inline void crew_open(Crew *c, void (*fn)(void *)) { crew_open_n(c, fn, 2); }
static inline void crew_open3(Crew *c, void (*fn)(void *)) { crew_open_n(c, fn, 3); }

static inline void crew_job(Crew *c, void *job) { if (c->n < CREW_JOBS) c->job[c->n++] = job; }

/* The jobs given with crew_job begin; the caller goes on with its own work */
static inline void crew_start(Crew *c)
{
    if (!c->n) return;
    pthread_mutex_lock(&c->m);
    c->jobs = c->left = c->n;
    c->next = 0;
    pthread_cond_broadcast(&c->go);
    pthread_mutex_unlock(&c->m);
}

/* Helps with the jobs left, then waits for the last one. false: there was none */
static inline bool crew_finish(Crew *c)
{
    if (!c->n) return false;
    crew_work(c, false);
    pthread_mutex_lock(&c->m);
    while (c->left > 0) pthread_cond_wait(&c->done, &c->m);
    c->jobs = c->next = c->n = 0;
    pthread_mutex_unlock(&c->m);
    return true;
}

/* The threads end */
static inline void crew_close(Crew *c)
{
    if (!c->open) return;
    pthread_mutex_lock(&c->m);
    c->quit = true;
    pthread_cond_broadcast(&c->go);
    pthread_mutex_unlock(&c->m);
    for (int i = 0; i < c->threads; i++) pthread_join(c->th[i], NULL);
    pthread_mutex_destroy(&c->m);
    pthread_cond_destroy(&c->go);
    pthread_cond_destroy(&c->done);
    c->open = c->quit = false;
    c->threads = 0;
}
#endif

#endif
