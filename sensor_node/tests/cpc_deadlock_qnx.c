/* P2-10 (optional) CP-C deadlock demo.
 *
 * Two worker threads need two locks (stand-ins for the ring-buffer mutex and
 * the alarm_state mutex).
 *   --mode=baseline   : worker A takes ring -> alarm, worker B takes
 *                       alarm -> ring (opposite order). A plain lock would
 *                       hang forever; we use pthread_mutex_timedlock(100 ms)
 *                       so the deadlock is DETECTED and RECOVERED (back off,
 *                       release, retry) and the system never hangs.
 *   --mode=resolution : both workers use the uniform order ring -> alarm
 *                       (file 01 §3.7 rule 2), so no deadlock can form.
 * Prints iterations and timeout count. */

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LOCK_TIMEOUT_NS 100000000L
#define HOLD_NS 2000000L

static pthread_mutex_t ring_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t alarm_lock = PTHREAD_MUTEX_INITIALIZER;
static _Atomic int stop;
static _Atomic unsigned long iterations;
static _Atomic unsigned long timeouts;
static int resolution;

static void pause_ns(long ns)
{
    struct timespec ts = {0, ns};
    (void)nanosleep(&ts, NULL);
}

static int lock_with_timeout(pthread_mutex_t *m)
{
    struct timespec until;

    (void)clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_nsec += LOCK_TIMEOUT_NS;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_nsec -= 1000000000L;
        ++until.tv_sec;
    }
    return pthread_mutex_timedlock_monotonic(m, &until);
}

static void *worker(void *arg)
{
    int reversed = (int)(intptr_t)arg && !resolution;
    pthread_mutex_t *first = reversed ? &alarm_lock : &ring_lock;
    pthread_mutex_t *second = reversed ? &ring_lock : &alarm_lock;

    while (!atomic_load(&stop)) {
        if (lock_with_timeout(first) != 0) {
            atomic_fetch_add(&timeouts, 1);
            continue;
        }
        pause_ns(HOLD_NS); /* widen the window so the opposite order collides */
        if (lock_with_timeout(second) == ETIMEDOUT) {
            /* Deadlock detected: back off and retry. */
            atomic_fetch_add(&timeouts, 1);
            (void)pthread_mutex_unlock(first);
            pause_ns(HOLD_NS * ((int)(intptr_t)arg + 1));
            continue;
        }
        atomic_fetch_add(&iterations, 1);
        (void)pthread_mutex_unlock(second);
        (void)pthread_mutex_unlock(first);
        pause_ns(HOLD_NS);
    }
    return NULL;
}

int main(int argc, char **argv)
{
    pthread_t a;
    pthread_t b;
    int seconds = 5;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--mode=resolution") == 0) resolution = 1;
        else if (strcmp(argv[i], "--mode=baseline") == 0) resolution = 0;
        else if (strncmp(argv[i], "--duration=", 11) == 0) seconds = atoi(argv[i] + 11);
    }
    fprintf(stderr, "CPC mode=%s lock_order=%s timeout_ms=100 duration_s=%d\n",
            resolution ? "resolution" : "baseline",
            resolution ? "uniform ring->alarm" : "opposite A:ring->alarm B:alarm->ring",
            seconds);
    if (pthread_create(&a, NULL, worker, (void *)(intptr_t)0) != 0) return 1;
    if (pthread_create(&b, NULL, worker, (void *)(intptr_t)1) != 0) return 1;
    for (i = 0; i < seconds; ++i) pause_ns(999999999L);
    atomic_store(&stop, 1);
    (void)pthread_join(a, NULL);
    (void)pthread_join(b, NULL);
    fprintf(stderr, "CPC_SUMMARY mode=%s iterations=%lu timeouts=%lu hung=no\n",
            resolution ? "resolution" : "baseline",
            atomic_load(&iterations), atomic_load(&timeouts));
    return 0;
}
