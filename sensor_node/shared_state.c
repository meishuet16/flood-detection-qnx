/* Owner: P2. Shared alarm state between fusion (writer) and actuator (reader).
 *
 * CP-A: the mutex protocol depends on --mode.
 *   baseline          -> PTHREAD_PRIO_NONE  (QNX default is inherit, so we
 *                        must set NONE explicitly to reproduce the inversion)
 *   pi_only/resolution-> PTHREAD_PRIO_INHERIT
 * Inside the lock: copy, update counters, signal. Nothing else. */

#include "shared_state.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define WAIT_SLICE_NS 100000000L /* actuator re-checks its stop flag every 100 ms */

static pthread_mutex_t alarm_mutex;
static pthread_cond_t alarm_cond;
static alarm_state_t alarm_state;

static const char *protocol_name(int protocol)
{
    switch (protocol) {
    case PTHREAD_PRIO_NONE: return "PTHREAD_PRIO_NONE";
    case PTHREAD_PRIO_INHERIT: return "PTHREAD_PRIO_INHERIT";
    case PTHREAD_PRIO_PROTECT: return "PTHREAD_PRIO_PROTECT";
    default: return "UNKNOWN";
    }
}

static const char *mode_name(run_mode_t mode)
{
    switch (mode) {
    case MODE_BASELINE: return "baseline";
    case MODE_PI_ONLY: return "pi_only";
    case MODE_RESOLUTION: return "resolution";
    default: return "unknown";
    }
}

int shared_state_init(run_mode_t mode)
{
    pthread_mutexattr_t mattr;
    pthread_condattr_t cattr;
    int wanted = (mode == MODE_BASELINE) ? PTHREAD_PRIO_NONE
                                         : PTHREAD_PRIO_INHERIT;
    int actual = -1;
    int error;

    memset(&alarm_state, 0, sizeof(alarm_state));
    alarm_state.risk = RISK_NORMAL;

    error = pthread_mutexattr_init(&mattr);
    if (error != 0) return -error;
    error = pthread_mutexattr_setprotocol(&mattr, wanted);
    if (error == 0) error = pthread_mutex_init(&alarm_mutex, &mattr);
    if (error == 0) error = pthread_mutexattr_getprotocol(&mattr, &actual);
    (void)pthread_mutexattr_destroy(&mattr);
    if (error != 0) {
        fprintf(stderr, "SHARED_STATE_FAIL mutex error=%d\n", error);
        return -error;
    }

    error = pthread_condattr_init(&cattr);
    if (error == 0) error = pthread_condattr_setclock(&cattr, CLOCK_MONOTONIC);
    if (error == 0) error = pthread_cond_init(&alarm_cond, &cattr);
    (void)pthread_condattr_destroy(&cattr);
    if (error != 0) {
        fprintf(stderr, "SHARED_STATE_FAIL cond error=%d\n", error);
        (void)pthread_mutex_destroy(&alarm_mutex);
        return -error;
    }

    fprintf(stderr, "SHARED_STATE mode=%s mutex_protocol=%s\n",
            mode_name(mode), protocol_name(actual));
    if (actual != wanted) return -EPROTO;
    return 0;
}

void shared_state_publish(risk_t risk, uint32_t seq, uint64_t sample_ts_ns,
                          int32_t level_mm)
{
    (void)pthread_mutex_lock(&alarm_mutex);
    if (alarm_state.risk != (uint8_t)risk) alarm_state.acked = 0u;
    alarm_state.risk = (uint8_t)risk;
    alarm_state.seq = seq;
    alarm_state.sample_ts_ns = sample_ts_ns;
    alarm_state.level_mm = level_mm;
    ++alarm_state.version;
    (void)pthread_cond_signal(&alarm_cond);
    (void)pthread_mutex_unlock(&alarm_mutex);
}

void shared_state_get(alarm_state_t *copy)
{
    (void)pthread_mutex_lock(&alarm_mutex);
    *copy = alarm_state;
    (void)pthread_mutex_unlock(&alarm_mutex);
}

void shared_state_wait(alarm_state_t *copy, uint32_t last_ver)
{
    struct timespec until;

    (void)clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_nsec += WAIT_SLICE_NS;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_nsec -= 1000000000L;
        ++until.tv_sec;
    }

    (void)pthread_mutex_lock(&alarm_mutex);
    /* while loop: guards against spurious wake-ups (P2-03). */
    while (alarm_state.version == last_ver) {
        if (pthread_cond_timedwait(&alarm_cond, &alarm_mutex, &until) ==
            ETIMEDOUT) {
            break;
        }
    }
    *copy = alarm_state;
    (void)pthread_mutex_unlock(&alarm_mutex);
}

void shared_state_ack(void)
{
    (void)pthread_mutex_lock(&alarm_mutex);
    if (alarm_state.risk == RISK_CRITICAL && !alarm_state.acked) {
        alarm_state.acked = 1u;
        ++alarm_state.version;
        (void)pthread_cond_signal(&alarm_cond);
    }
    (void)pthread_mutex_unlock(&alarm_mutex);
}

void shared_state_set_degraded(int on)
{
    uint8_t value = on ? 1u : 0u;

    (void)pthread_mutex_lock(&alarm_mutex);
    if (alarm_state.degraded != value) {
        alarm_state.degraded = value;
        ++alarm_state.version;
        (void)pthread_cond_signal(&alarm_cond);
    }
    (void)pthread_mutex_unlock(&alarm_mutex);
}

void shared_state_lock(void)
{
    (void)pthread_mutex_lock(&alarm_mutex);
}

void shared_state_unlock(void)
{
    (void)pthread_mutex_unlock(&alarm_mutex);
}
