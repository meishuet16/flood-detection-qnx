/* Registered-event context outlives the subscription reply while its client
 * thread/connection live. Never reply twice or deliver while state is locked. */
#include "events.h"

#include "flood_cfg.h"
#include "rt_util.h"
#include "tlog.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SUBSCRIPTIONS 8u
#define CORRELATIONS 8u
#define ACCEPTED_RECORDS 8u
#define REJECTIONS 8u
#define DEDUPE_RECORDS 8u

enum { RISK_NORMAL_VALUE = 0, RISK_CRITICAL_VALUE = 3,
       RISK_DEGRADED_VALUE = 4 };

typedef struct {
    int used;
    int closing;
    int scoid;
    int pending;
    int level;
    int inflight;
    uint64_t generation;
    rcvid_t rcvid;
    struct sigevent event;
    uint32_t notified_seq[DEDUPE_RECORDS];
    unsigned notified_next;
} subscription_t;

typedef struct {
    int used;
    int scoid;
    uint32_t seq;
    int level;
    uint64_t at;
} anomaly_correlation_t;

typedef struct {
    int used;
    int scoid;
    uint32_t seq;
    int level;
    int notified;
    uint64_t at;
} accepted_record_t;

typedef struct {
    int used;
    int scoid;
    uint32_t seq;
    uint64_t at;
} rejected_record_t;

static subscription_t subs[SUBSCRIPTIONS];
static anomaly_correlation_t correlations[CORRELATIONS];
static accepted_record_t accepted[ACCEPTED_RECORDS];
static rejected_record_t rejected[REJECTIONS];
static pthread_mutex_t mutex;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int stopping;
static unsigned correlation_next;
static unsigned accepted_next;
static unsigned rejected_next;
static uint64_t generation;
static int have_risk;
static uint8_t last_severity;
static int was_degraded;

static void checked(int error)
{
    if (error) abort();
}

static int fresh(uint64_t now, uint64_t at)
{
    return now >= at && now - at <= STALE_NS;
}

static void expire_locked(uint64_t now)
{
    for (unsigned i = 0; i < CORRELATIONS; ++i) {
        if (correlations[i].used && !fresh(now, correlations[i].at)) {
            memset(&correlations[i], 0, sizeof(correlations[i]));
        }
    }
    for (unsigned i = 0; i < ACCEPTED_RECORDS; ++i) {
        if (accepted[i].used && !fresh(now, accepted[i].at)) {
            memset(&accepted[i], 0, sizeof(accepted[i]));
        }
    }
    for (unsigned i = 0; i < REJECTIONS; ++i) {
        if (rejected[i].used && !fresh(now, rejected[i].at)) {
            memset(&rejected[i], 0, sizeof(rejected[i]));
        }
    }
}

static int is_rejected_locked(int scoid, uint32_t seq)
{
    for (unsigned i = 0; i < REJECTIONS; ++i) {
        if (rejected[i].used && rejected[i].scoid == scoid &&
            rejected[i].seq == seq) return 1;
    }
    return 0;
}

static void clear_sequence_locked(int scoid, uint32_t seq)
{
    for (unsigned i = 0; i < CORRELATIONS; ++i) {
        if (correlations[i].used && correlations[i].scoid == scoid &&
            correlations[i].seq == seq) {
            memset(&correlations[i], 0, sizeof(correlations[i]));
        }
    }
}

static int has_accepted_sequence_locked(int scoid, uint32_t seq,
                                        uint64_t now)
{
    for (unsigned i = 0; i < ACCEPTED_RECORDS; ++i) {
        if (accepted[i].used && accepted[i].scoid == scoid &&
            accepted[i].seq == seq && fresh(now, accepted[i].at)) return 1;
    }
    return 0;
}

static void clear_connection_locked(int scoid)
{
    for (unsigned i = 0; i < CORRELATIONS; ++i) {
        if (correlations[i].used && correlations[i].scoid == scoid) {
            memset(&correlations[i], 0, sizeof(correlations[i]));
        }
    }
    for (unsigned i = 0; i < ACCEPTED_RECORDS; ++i) {
        if (accepted[i].used && accepted[i].scoid == scoid) {
            memset(&accepted[i], 0, sizeof(accepted[i]));
        }
    }
    for (unsigned i = 0; i < REJECTIONS; ++i) {
        if (rejected[i].used && rejected[i].scoid == scoid) {
            memset(&rejected[i], 0, sizeof(rejected[i]));
        }
    }
}

static int remember_notification_locked(subscription_t *subscription,
                                        uint32_t seq)
{
    for (unsigned i = 0; i < DEDUPE_RECORDS; ++i) {
        if (subscription->notified_seq[i] == seq) return 0;
    }
    subscription->notified_seq[subscription->notified_next] = seq;
    subscription->notified_next =
        (subscription->notified_next + 1u) % DEDUPE_RECORDS;
    return 1;
}

static void notify_subscribers_locked(uint32_t seq, int level)
{
    int queued = 0;
    for (unsigned i = 0; i < SUBSCRIPTIONS; ++i) {
        subscription_t *subscription = &subs[i];
        if (!subscription->used || subscription->closing ||
            !remember_notification_locked(subscription, seq)) continue;
        subscription->pending = 1;
        subscription->level = level;
        queued = 1;
    }
    if (queued) checked(pthread_cond_signal(&changed));
}

static accepted_record_t *find_accepted_locked(int scoid, uint32_t seq,
                                                int level, uint64_t now)
{
    for (unsigned i = 0; i < ACCEPTED_RECORDS; ++i) {
        accepted_record_t *record = &accepted[i];
        if (record->used && record->scoid == scoid && record->seq == seq &&
            record->level == level && fresh(now, record->at)) return record;
    }
    return NULL;
}

static int take_correlation_locked(int scoid, uint32_t seq, int level,
                                   uint64_t now)
{
    int matched = 0;
    for (unsigned i = 0; i < CORRELATIONS; ++i) {
        anomaly_correlation_t *correlation = &correlations[i];
        if (correlation->used && correlation->scoid == scoid &&
            correlation->seq == seq && correlation->level == level &&
            fresh(now, correlation->at)) {
            memset(correlation, 0, sizeof(*correlation));
            matched = 1;
        }
    }
    return matched;
}

static void *deliver(void *unused)
{
    (void)unused;
    int error = rt_set_sched(SCHED_FIFO, 10);
    if (!error) error = rt_print_self("broker-event-delivery", SCHED_FIFO, 10);
    if (error) return (void *)(intptr_t)error;

    checked(pthread_mutex_lock(&mutex));
    for (;;) {
        int slot = -1;
        for (unsigned i = 0; i < SUBSCRIPTIONS; ++i) {
            if (subs[i].used && !subs[i].closing && subs[i].pending) {
                slot = (int)i;
                break;
            }
        }
        if (slot < 0) {
            if (stopping) break;
            checked(pthread_cond_wait(&changed, &mutex));
            continue;
        }

        subscription_t job = subs[slot];
        subs[slot].pending = 0;
        ++subs[slot].inflight;
        checked(pthread_mutex_unlock(&mutex));

        job.event.sigev_value.sival_int = job.level;
        int result = MsgDeliverEvent(job.rcvid, &job.event);
        int deliver_error = result == -1 ? errno : 0;
        (void)tlog_emit("events", result == -1 ? "EVENT_FAIL" : "EVENT_SENT",
                        0, job.scoid, deliver_error,
                        "registered anomaly value=water_mm");

        checked(pthread_mutex_lock(&mutex));
        --subs[slot].inflight;
        /* A revoked/replaced handle cannot delete a newer subscription. */
        if ((deliver_error == ESRCH || deliver_error == EBADF ||
             deliver_error == EINVAL) &&
            subs[slot].generation == job.generation) {
            subs[slot].used = 0;
        }
        checked(pthread_cond_broadcast(&changed));
    }
    checked(pthread_mutex_unlock(&mutex));
    return NULL;
}

int broker_events_init(void)
{
    pthread_mutexattr_t attributes;
    int error = pthread_mutexattr_init(&attributes);
    if (error) return error;
    error = pthread_mutexattr_setprotocol(&attributes, PTHREAD_PRIO_INHERIT);
    if (!error) error = pthread_mutex_init(&mutex, &attributes);
    int destroy_error = pthread_mutexattr_destroy(&attributes);
    if (error || destroy_error) return error ? error : destroy_error;

    memset(subs, 0, sizeof(subs));
    memset(correlations, 0, sizeof(correlations));
    memset(accepted, 0, sizeof(accepted));
    memset(rejected, 0, sizeof(rejected));
    stopping = 0;
    correlation_next = 0u;
    accepted_next = 0u;
    rejected_next = 0u;
    generation = 0u;
    have_risk = 0;
    last_severity = 0u;
    was_degraded = 0;
    error = pthread_create(&thread, NULL, deliver, NULL);
    if (error) {
        int clean = pthread_mutex_destroy(&mutex);
        return clean ? clean : error;
    }
    return 0;
}

int broker_events_shutdown(void)
{
    checked(pthread_mutex_lock(&mutex));
    stopping = 1;
    checked(pthread_cond_broadcast(&changed));
    checked(pthread_mutex_unlock(&mutex));
    void *result = NULL;
    int error = pthread_join(thread, &result);
    int clean = pthread_mutex_destroy(&mutex);
    return error ? error : result ? (int)(intptr_t)result : clean;
}

void broker_events_anomaly(int scoid, uint32_t seq, int level, uint64_t now)
{
    if (seq == 0u || level < 0 || level > LVL_MAX_MM) return;

    checked(pthread_mutex_lock(&mutex));
    expire_locked(now);
    accepted_record_t *record = find_accepted_locked(scoid, seq, level, now);
    if (record) {
        if (!record->notified) {
            record->notified = 1;
            notify_subscribers_locked(seq, level);
        }
        checked(pthread_mutex_unlock(&mutex));
        return;
    }
    if (is_rejected_locked(scoid, seq)) {
        checked(pthread_mutex_unlock(&mutex));
        return;
    }

    for (unsigned i = 0; i < CORRELATIONS; ++i) {
        anomaly_correlation_t *correlation = &correlations[i];
        if (correlation->used && correlation->scoid == scoid &&
            correlation->seq == seq && correlation->level == level) {
            checked(pthread_mutex_unlock(&mutex));
            return;
        }
    }

    unsigned slot = CORRELATIONS;
    for (unsigned i = 0; i < CORRELATIONS; ++i) {
        if (!correlations[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == CORRELATIONS) {
        slot = correlation_next++ % CORRELATIONS;
    }
    correlations[slot] = (anomaly_correlation_t){
        .used = 1, .scoid = scoid, .seq = seq, .level = level, .at = now
    };
    checked(pthread_mutex_unlock(&mutex));
}

void broker_events_reject(int scoid, uint32_t seq, uint64_t now)
{
    if (seq == 0u) return;
    checked(pthread_mutex_lock(&mutex));
    expire_locked(now);
    clear_sequence_locked(scoid, seq);
    /* A replay/reject of an already accepted sequence cannot revoke that
       record's authority to match its delayed companion pulse. */
    if (has_accepted_sequence_locked(scoid, seq, now)) {
        checked(pthread_mutex_unlock(&mutex));
        return;
    }

    unsigned slot = REJECTIONS;
    for (unsigned i = 0; i < REJECTIONS; ++i) {
        if (rejected[i].used && rejected[i].scoid == scoid &&
            rejected[i].seq == seq) {
            slot = i;
            break;
        }
        if (!rejected[i].used && slot == REJECTIONS) slot = i;
    }
    if (slot == REJECTIONS) slot = rejected_next++ % REJECTIONS;
    rejected[slot] = (rejected_record_t){
        .used = 1, .scoid = scoid, .seq = seq, .at = now
    };
    checked(pthread_mutex_unlock(&mutex));
}

int broker_events_accept(const flood_hdr_t *header, const sensor_rec_t *record,
                         void *context)
{
    broker_event_context_t *event_context = context;
    if (!event_context) return header->kind == MSG_SUBSCRIBE ? ENOTSUP : 0;

    checked(pthread_mutex_lock(&mutex));
    expire_locked(event_context->now);
    if (header->kind == MSG_SUBSCRIBE) {
        int slot = -1;
        for (unsigned i = 0; i < SUBSCRIPTIONS; ++i) {
            if (subs[i].used && subs[i].scoid == event_context->scoid) {
                slot = (int)i;
                break;
            }
        }
        if (slot < 0) {
            for (unsigned i = 0; i < SUBSCRIPTIONS; ++i) {
                if (!subs[i].used && !subs[i].inflight && !subs[i].closing) {
                    slot = (int)i;
                    break;
                }
            }
        }
        if (slot < 0 || subs[slot].closing) {
            checked(pthread_mutex_unlock(&mutex));
            return ENOSPC;
        }

        /* The kernel validates the opaque registered handle on delivery. */
        subscription_t *subscription = &subs[slot];
        subscription->used = 1;
        subscription->scoid = event_context->scoid;
        subscription->rcvid = event_context->rcvid;
        memcpy(&subscription->event, event_context->event,
               sizeof(subscription->event));
        subscription->generation = ++generation;
        subscription->pending = 0;
        memset(subscription->notified_seq, 0,
               sizeof(subscription->notified_seq));
        subscription->notified_next = 0u;
    } else if (header->kind == MSG_SENSOR && record) {
        uint8_t severity = record->risk <= RISK_CRITICAL_VALUE
            ? record->risk : RISK_NORMAL_VALUE;
        int degraded = record->risk == RISK_DEGRADED_VALUE;
        int notify = 0;
        if (!have_risk) {
            notify = degraded || severity > RISK_NORMAL_VALUE;
        } else if (degraded && !was_degraded) {
            notify = 1;
        } else if (!degraded && was_degraded) {
            notify = severity > RISK_NORMAL_VALUE;
        } else if (!degraded && !was_degraded &&
                   severity > last_severity) {
            notify = 1;
        }
        have_risk = 1;
        last_severity = severity;
        was_degraded = degraded;

        unsigned slot = accepted_next++ % ACCEPTED_RECORDS;
        accepted[slot] = (accepted_record_t){
            .used = 1,
            .scoid = event_context->scoid,
            .seq = record->seq,
            .level = record->level_mm,
            .notified = notify,
            .at = event_context->now
        };

        for (unsigned i = 0; i < REJECTIONS; ++i) {
            if (rejected[i].used && rejected[i].scoid == event_context->scoid &&
                rejected[i].seq == record->seq) {
                memset(&rejected[i], 0, sizeof(rejected[i]));
            }
        }
        if (take_correlation_locked(event_context->scoid, record->seq,
                                    record->level_mm, event_context->now)) {
            notify = 1;
            accepted[slot].notified = 1;
        }
        if (notify) {
            notify_subscribers_locked(record->seq, record->level_mm);
        }
    }
    checked(pthread_mutex_unlock(&mutex));
    return 0;
}

int broker_events_disconnect(int scoid)
{
    checked(pthread_mutex_lock(&mutex));
    int slot = -1;
    for (unsigned i = 0; i < SUBSCRIPTIONS; ++i) {
        if ((subs[i].used || subs[i].closing) && subs[i].scoid == scoid) {
            if (subs[i].closing) {
                checked(pthread_mutex_unlock(&mutex));
                return EALREADY;
            }
            slot = (int)i;
            subs[i].closing = 1;
            break;
        }
    }
    clear_connection_locked(scoid);
    while (slot >= 0 && subs[slot].inflight) {
        checked(pthread_cond_wait(&changed, &mutex));
    }
    checked(pthread_mutex_unlock(&mutex));

    int result = ConnectDetach(scoid);
    int error = result == -1 ? errno : 0;
    checked(pthread_mutex_lock(&mutex));
    if (slot >= 0) memset(&subs[slot], 0, sizeof(subs[slot]));
    checked(pthread_mutex_unlock(&mutex));
    return error;
}
