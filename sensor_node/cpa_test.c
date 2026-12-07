/* Owner: P2. CP-A controlled priority-inversion test (file 01, Section 8.1).
 * Started by main.c only with --scenario=cpa_controlled.
 *
 * One trial every 500 ms:
 *  1. post cpa_start      -> uplink (15) takes alarm lock, posts cpa_locked,
 *                            holds 40 ms (baseline/pi_only) or copies only
 *  2. hog (22) wakes on cpa_locked and busy-spins 60 ms
 *  3. this thread (29), 2 ms after the hog starts, publishes a test risk
 *     (ADVISORY <-> WARNING) with sample_ts_ns = now
 *  4. actuator (30) wakes and logs latency / DEADLINE_MISS */

#include "app.h"
#include "shared_state.h"
#include "p1_cpa_sync.h"
#include "p1_log.h"
#include "p1_runtime.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/neutrino.h>
#include <time.h>

#define HOG_START_TIMEOUT_NS 200000000L

static sem_t hog_started;
static _Atomic uint64_t hog_start_ns;
static _Atomic uint32_t trial_no;

static uint64_t now_ns(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static struct timespec to_ts(uint64_t ns)
{
    struct timespec ts;

    ts.tv_sec = (time_t)(ns / UINT64_C(1000000000));
    ts.tv_nsec = (long)(ns % UINT64_C(1000000000));
    return ts;
}

static void sleep_until(uint64_t ns)
{
    struct timespec ts = to_ts(ns);

    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {
    }
}

static void *hog_thread(void *arg)
{
    app_cfg_t *app = (app_cfg_t *)arg;

    if (p1_thread_startup("cpa_hog", PRIO_HOG) != 0) return NULL;
    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        uint64_t start;
        uint32_t trial;

        if (p1_cpa_wait_locked() != 0) break;
        start = now_ns();
        trial = atomic_load_explicit(&trial_no, memory_order_relaxed);
        atomic_store_explicit(&hog_start_ns, start, memory_order_release);
        (void)sem_post(&hog_started);
        (void)nanospin_ns((unsigned long)CPA_HOG_BUSY_NS);
        p1_log_emit_at("cpa_hog", "HOG_START", start, trial, PRIO_HOG,
                       (int64_t)CPA_HOG_BUSY_NS, "busy spin");
        p1_log_emit("cpa_hog", "HOG_END", trial, PRIO_HOG,
                    (int64_t)(now_ns() - start), "spun ns");
    }
    return NULL;
}

static int start_hog(pthread_t *thread, app_cfg_t *app)
{
    pthread_attr_t attr;
    struct sched_param param;
    int error = pthread_attr_init(&attr);

    if (error != 0) return error;
    error = pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    param.sched_priority = PRIO_HOG;
    if (error == 0) error = pthread_attr_setschedparam(&attr, &param);
    if (error == 0) error = pthread_create(thread, &attr, hog_thread, app);
    (void)pthread_attr_destroy(&attr);
    return error;
}

void *cpa_test_thread(void *arg)
{
    app_cfg_t *app = (app_cfg_t *)arg;
    pthread_t hog;
    uint64_t next;
    uint32_t trials = 0u;
    uint32_t no_hog = 0u;
    int error;

    if (app == NULL || p1_thread_startup("cpa_test", PRIO_CPA_TRIGGER) != 0) {
        return NULL;
    }
    if (sem_init(&hog_started, 0, 0u) == -1) {
        p1_runtime_fail(errno);
        return NULL;
    }
    error = start_hog(&hog, app);
    if (error != 0) {
        fprintf(stderr, "CPA_FAIL hog create error=%d\n", error);
        p1_runtime_fail(error);
        (void)sem_destroy(&hog_started);
        return NULL;
    }
    fprintf(stderr, "CPA_TEST start mode=%d period_ns=%llu hold_ns=%llu hog_ns=%llu delay_ns=%llu\n",
            (int)app->mode, (unsigned long long)CPA_TRIAL_PERIOD_NS,
            (unsigned long long)CPA_LOCK_HOLD_NS,
            (unsigned long long)CPA_HOG_BUSY_NS,
            (unsigned long long)CPA_TRIGGER_DELAY_NS);

    /* Let sampler/fusion/uplink settle for one period first. */
    next = now_ns() + CPA_TRIAL_PERIOD_NS;
    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        struct timespec limit;
        uint64_t hog_ts;
        uint64_t trigger_ts;
        uint64_t published_ts;
        risk_t risk;

        sleep_until(next);
        next += CPA_TRIAL_PERIOD_NS;
        if (atomic_load_explicit(&app->stop, memory_order_acquire)) break;

        ++trials;
        atomic_store_explicit(&trial_no, trials, memory_order_relaxed);
        p1_log_emit("cpa_test", "TRIAL", trials, (int64_t)app->mode, 0,
                    "post cpa_start");
        p1_cpa_post_start();

        limit = to_ts(now_ns() + HOG_START_TIMEOUT_NS);
        if (sem_timedwait_monotonic(&hog_started, &limit) == -1) {
            ++no_hog;
            p1_log_emit("cpa_test", "TRIAL_SKIP", trials, errno, 0,
                        "hog did not start");
            continue;
        }
        hog_ts = atomic_load_explicit(&hog_start_ns, memory_order_acquire);
        sleep_until(hog_ts + CPA_TRIGGER_DELAY_NS);

        risk = (trials & 1u) ? RISK_WARNING : RISK_ADVISORY;
        trigger_ts = now_ns();
        shared_state_publish(risk, trials, trigger_ts, 0);
        published_ts = now_ns();
        p1_log_emit_at("cpa_test", "CPA_TRIGGER", trigger_ts, trials, risk,
                       (int64_t)(published_ts - trigger_ts),
                       "publish blocked ns");
    }

    fprintf(stderr, "CPA_TEST_SUMMARY trials=%u skipped=%u\n", trials, no_hog);
    p1_cpa_sync_stop(); /* wakes the hog if it is waiting */
    (void)pthread_join(hog, NULL);
    (void)sem_destroy(&hog_started);
    return NULL;
}
