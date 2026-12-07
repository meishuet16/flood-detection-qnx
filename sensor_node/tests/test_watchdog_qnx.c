/* P2-08 acceptance: stop the sampler heartbeat for 1 s and check that the
 * watchdog reports HB_MISS, sets DEGRADED, and clears it after recovery.
 * Links the real watchdog.c, shared_state.c, p1_log.c and p1_runtime.c. */

#include "app.h"
#include "p1_log.h"
#include "shared_state.h"
#include "watchdog.h"

#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static app_cfg_t app;
static _Atomic int stall_sampler;

static void sleep_ms(long ms)
{
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    while (nanosleep(&ts, &ts) != 0) {
    }
}

static int start_fifo(pthread_t *t, void *(*fn)(void *), int prio)
{
    pthread_attr_t attr;
    struct sched_param p;
    int error = pthread_attr_init(&attr);

    if (error != 0) return error;
    (void)pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    (void)pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    p.sched_priority = prio;
    (void)pthread_attr_setschedparam(&attr, &p);
    error = pthread_create(t, &attr, fn, &app);
    (void)pthread_attr_destroy(&attr);
    return error;
}

/* Stands in for sampler / fusion / uplink: kicks every 100 ms. */
static void *kicker(void *arg)
{
    (void)arg;
    while (!atomic_load(&app.stop)) {
        if (!atomic_load(&stall_sampler)) wd_kick(WD_SAMPLER);
        wd_kick(WD_FUSION);
        wd_kick(WD_UPLINK);
        sleep_ms(100);
    }
    return NULL;
}

static int degraded_now(void)
{
    alarm_state_t s;

    shared_state_get(&s);
    return s.degraded;
}

int main(void)
{
    pthread_t wd;
    pthread_t kick;
    int before;
    int during;
    int after;
    int pass;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    atomic_init(&app.stop, 0);
    if (shared_state_init(MODE_RESOLUTION) != 0) return 1;
    wd_init();
    if (p1_log_init("/tmp/p2_wd_test") != 0) return 1;
    if (start_fifo(&kick, kicker, PRIO_SAMPLER) != 0) return 1;
    if (start_fifo(&wd, watchdog_thread, PRIO_WATCHDOG) != 0) return 1;

    sleep_ms(1000);
    before = degraded_now();
    atomic_store(&stall_sampler, 1);
    fprintf(stderr, "TEST stall sampler heartbeat for 1 s\n");
    sleep_ms(1000);
    during = degraded_now();
    atomic_store(&stall_sampler, 0);
    sleep_ms(1000);
    after = degraded_now();

    atomic_store(&app.stop, 1);
    (void)pthread_join(wd, NULL);
    (void)pthread_join(kick, NULL);
    (void)p1_log_shutdown();

    pass = before == 0 && during == 1 && after == 0;
    fprintf(stderr, "%s watchdog before=%d during_stall=%d after_recovery=%d\n",
            pass ? "PASS" : "FAIL", before, during, after);
    return pass ? 0 : 1;
}
