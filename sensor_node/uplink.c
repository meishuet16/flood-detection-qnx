#include "app.h"

#include "p1_cpa_sync.h"
#include "p1_cpb.h"
#include "p1_anomaly.h"
#include "p1_log.h"
#include "p1_runtime.h"
#include "p1_uplink_adapter.h"
#include "ringbuf.h"
#include "shared_state.h"
#include "watchdog.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

#define UPLINK_TIMEOUT_NS UINT64_C(100000000)
#define UPLINK_RETRY_NS UINT64_C(1000000000)
#define CPA_POLL_NS 1000000L

enum {
    P1_REJECT_REPLAY = -5,
    P1_REJECT_STALE = -6
};

typedef struct {
    int coid;
    uint64_t next_retry_ns;
    uint64_t sent;
    uint64_t accepted;
    uint64_t rejected;
    uint64_t replayed;
    uint64_t timeouts;
    uint64_t disconnects;
    uint64_t out_of_order;
    uint64_t stale_drops;
    uint32_t highest_sent_seq;
} uplink_stats_t;

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0u;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static void close_broker(uplink_stats_t *stats, uint32_t seq, int error)
{
    uint64_t now = monotonic_ns();
    if (stats->coid != -1) {
        (void)name_close(stats->coid);
        stats->coid = -1;
    }
    p1_anomaly_reset_accepted();
    ++stats->disconnects;
    stats->next_retry_ns = now == 0u ? UPLINK_RETRY_NS : now + UPLINK_RETRY_NS;
    p1_log_emit("uplink", "DISCONNECT", seq, error,
                (int64_t)stats->disconnects, "broker connection closed");
}

static int open_broker(uplink_stats_t *stats, uint32_t seq)
{
    uint64_t now = monotonic_ns();
    if (stats->coid != -1) return 1;
    if (now == 0u || now < stats->next_retry_ns) return 0;
    stats->coid = name_open(BROKER_NAME, 0);
    if (stats->coid == -1) {
        int error = errno;
        stats->next_retry_ns = now + UPLINK_RETRY_NS;
        ++stats->disconnects;
        p1_log_emit("uplink", "DISCONNECT", seq, error,
                    (int64_t)stats->disconnects, "name_open failed; retry in 1s");
        return 0;
    }
    p1_log_emit("uplink", "RECONNECT", seq, 1,
                (int64_t)stats->disconnects, "name_open succeeded");
    return 1;
}

static int record_is_stale(const sensor_rec_t *record, uint64_t now)
{
    return now == 0u || record->sample_ts_ns == 0u ||
           now < record->sample_ts_ns ||
           now - record->sample_ts_ns > STALE_NS;
}

static int send_record(uplink_stats_t *stats, const sensor_rec_t *record)
{
    alarm_state_t alarm;
    flood_sensor_msg_t message;
    flood_reply_t reply;
    uint64_t now;
    uint64_t timeout_ns = UPLINK_TIMEOUT_NS;
    int send_result;
    int pulse_result;

    if (record == NULL) return -1;
    wd_kick(WD_UPLINK);
    now = monotonic_ns();
    if (record_is_stale(record, now)) {
        ++stats->stale_drops;
        p1_log_emit("uplink", "MSG_REJ", record->seq, P1_REJECT_STALE,
                    (int64_t)stats->stale_drops, "sample timestamp is stale");
        return 0;
    }
    p1_log_emit("uplink", "MSG_RX", record->seq, record->level_mm,
                0, "record selected for broker");
    if (!open_broker(stats, record->seq)) return 0;

    now = monotonic_ns();
    if (record_is_stale(record, now)) {
        ++stats->stale_drops;
        p1_log_emit("uplink", "MSG_REJ", record->seq, P1_REJECT_STALE,
                    (int64_t)stats->stale_drops,
                    "sample became stale while opening broker");
        return 0;
    }
    shared_state_get(&alarm);
    now = monotonic_ns();
    if (record_is_stale(record, now)) {
        ++stats->stale_drops;
        p1_log_emit("uplink", "MSG_REJ", record->seq, P1_REJECT_STALE,
                    (int64_t)stats->stale_drops,
                    "sample became stale before message build");
        return 0;
    }
    if (p1_uplink_build_message(record, alarm.risk, now, &message) != 0) {
        p1_log_emit("uplink", "MSG_REJ", record->seq, errno, 0,
                    "message construction failed");
        return -1;
    }
    memset(&reply, 0, sizeof(reply));
    /* QNX name_attach() channels enable _NTO_CHF_UNBLOCK. P3's receive loop
       must consume _PULSE_CODE_UNBLOCK and MsgError/MsgReply the rcvid, or
       QNX intentionally keeps a REPLY-blocked sender asleep after timeout. */
    if (TimerTimeout(CLOCK_MONOTONIC,
            _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL,
            &timeout_ns, NULL) == -1) {
        int error = errno;
        close_broker(stats, record->seq, error);
        return 0;
    }
    send_result = MsgSend(stats->coid, &message, (int)sizeof(message),
                          &reply, (int)sizeof(reply));
    ++stats->sent;
    if (send_result == -1) {
        int error = errno;
        if (error == ETIMEDOUT) {
            ++stats->timeouts;
            p1_log_emit("uplink", "MSG_TIMEOUT", record->seq, error,
                        (int64_t)stats->timeouts, "bounded MsgSend timeout");
        }
        close_broker(stats, record->seq, error);
        return 0;
    }
    if (reply.status < 0) {
        ++stats->rejected;
        if (reply.status == P1_REJECT_REPLAY) ++stats->replayed;
        p1_log_emit("uplink", "MSG_REJ", record->seq, reply.status,
                    (int64_t)stats->replayed,
                    reply.status == P1_REJECT_REPLAY ? "E_REPLAY" : "broker reject");
        return 0;
    }
    if (reply.status != 0 || reply.seq_ack != record->seq) {
        p1_log_emit("uplink", "MSG_REJ", record->seq,
                    reply.status == 0 ? EPROTO : reply.status,
                    reply.seq_ack, "invalid broker acknowledgement");
        close_broker(stats, record->seq, EPROTO);
        return 0;
    }
    ++stats->accepted;
    if (record->seq < stats->highest_sent_seq) ++stats->out_of_order;
    if (record->seq > stats->highest_sent_seq) stats->highest_sent_seq = record->seq;
    p1_log_emit("uplink", "MSG_OK", record->seq, reply.status,
                reply.seq_ack, "broker acknowledged record");
    p1_anomaly_record_accepted(record->seq);
    {
        uint32_t pulse_seq = 0u;
        int32_t pulse_level = 0;
        pulse_result = p1_anomaly_flush(stats->coid, &pulse_seq,
                                        &pulse_level);
        if (pulse_result > 0) {
            p1_log_emit("uplink", "PULSE", pulse_seq, pulse_level,
                        PULSE_ANOMALY_SEQ,
                        "level pulse plus accepted-sample sequence tag sent");
        } else if (pulse_result < 0) {
            p1_log_emit("uplink", "PULSE_FAIL", record->seq,
                        -pulse_result, 0,
                        "accepted record; anomaly notification pulse failed");
            close_broker(stats, record->seq, -pulse_result);
        }
    }
    return 0;
}

static int latest_record(run_mode_t mode, sensor_rec_t *record,
                         uint32_t *seq_level, uint32_t *seq_rain)
{
    if (mode == MODE_BASELINE) {
        return p1_cpb_snapshot(record, seq_level, seq_rain);
    }
    return rb_latest(record) == 0 ? 1 : 0;
}

static int cpa_workload(app_cfg_t *app, uplink_stats_t *stats,
                        const sensor_rec_t *record)
{
    alarm_state_t alarm;
    flood_sensor_msg_t formatted;
    uint64_t lock_req;
    uint64_t lock_got;
    uint64_t lock_rel;

    if (app->mode != MODE_RESOLUTION) shared_state_get(&alarm);
    lock_req = monotonic_ns();
    if (lock_req == 0u) return -1;
    p1_log_emit_at("uplink", "LOCK_REQ", lock_req, record->seq,
                   app->mode, 0, "controlled CP-A trial");
    if (app->mode == MODE_RESOLUTION) {
        shared_state_get(&alarm);
        lock_got = monotonic_ns();
        lock_rel = lock_got;
        p1_cpa_post_locked();
        if (p1_uplink_build_message(record, alarm.risk, lock_got,
                                    &formatted) != 0) return -1;
    } else {
        /* The snapshot is copied first; the second acquire deliberately holds
           the alarm mutex across formatting and the 40 ms workload. */
        shared_state_lock();
        lock_got = monotonic_ns();
        p1_cpa_post_locked();
        if (p1_uplink_build_message(record, alarm.risk, lock_got,
                                    &formatted) != 0) {
            shared_state_unlock();
            return -1;
        }
        (void)nanospin_ns((unsigned long)CPA_LOCK_HOLD_NS);
        lock_rel = monotonic_ns();
        shared_state_unlock();
    }
    p1_log_emit_at("uplink", "LOCK_GOT", lock_got, record->seq,
                   (int64_t)(lock_got - lock_req), app->mode,
                   app->mode == MODE_RESOLUTION ? "copy-only lock" : "alarm lock");
    p1_log_emit_at("uplink", "LOCK_REL", lock_rel, record->seq,
                   (int64_t)(lock_rel - lock_got), app->mode,
                   "lock released before IPC");
    (void)stats;
    return send_record(stats, record);
}

static int read_baseline_record(uplink_stats_t *stats, app_cfg_t *app,
                                uint64_t *generation, uint32_t *last_seq,
                                sensor_rec_t *held, int *has_held)
{
    sensor_rec_t record;
    uint32_t seq_level = 0u;
    uint32_t seq_rain = 0u;
    int wait_result = rb_wait_event(generation, &app->stop);
    int snapshot;

    if (wait_result == -1) return -1;
    if (wait_result == 1) return 0;
    snapshot = p1_cpb_snapshot(&record, &seq_level, &seq_rain);
    if (snapshot < 0) return -1;
    if (snapshot == 0 || record.seq <= *last_seq) return 0;
    *last_seq = record.seq;
    wd_kick(WD_UPLINK);
    if (strcmp(app->scenario, "cpa_controlled") == 0) {
        return send_record(stats, &record);
    }
    if (*has_held) {
        /* CP-B deliberately sends the newer immutable record first. */
        ++stats->out_of_order;
        p1_log_emit("uplink", "CPB_ORDER", record.seq, held->seq,
                    record.seq, "newer record sent before held older record");
        (void)send_record(stats, &record);
        (void)send_record(stats, held);
        *has_held = 0;
    } else {
        *held = record;
        *has_held = 1;
    }
    return 0;
}

void *uplink_thread(void *argument)
{
    app_cfg_t *app = argument;
    uplink_stats_t stats;
    uint32_t last_seq = 0u;
    uint64_t event_generation = 0u;
    sensor_rec_t held_record;
    sensor_rec_t cpa_record;
    int has_held_record = 0;
    int has_cpa_record = 0;

    memset(&stats, 0, sizeof(stats));
    stats.coid = -1;
    if (app == NULL || p1_thread_startup("uplink", PRIO_UPLINK) != 0) return NULL;
    if (rb_init() != 0) {
        p1_runtime_fail(EIO);
        return NULL;
    }

    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        int result;
        wd_kick(WD_UPLINK);
        if (strcmp(app->scenario, "cpa_controlled") == 0) {
            sensor_rec_t latest;
            uint32_t seq_level = 0u;
            uint32_t seq_rain = 0u;
            int available = latest_record(app->mode, &latest,
                                          &seq_level, &seq_rain);
            if (available < 0) {
                p1_runtime_fail(errno == 0 ? EIO : errno);
                break;
            }
            if (available > 0) {
                cpa_record = latest;
                has_cpa_record = 1;
            }
            int triggered = p1_cpa_try_start();
            if (triggered < 0) {
                p1_runtime_fail(-triggered);
                break;
            }
            if (triggered != 0) {
                if (has_cpa_record) {
                    if (cpa_workload(app, &stats, &cpa_record) != 0) {
                        p1_runtime_fail(errno == 0 ? EIO : errno);
                        break;
                    }
                    if (cpa_record.seq > last_seq) last_seq = cpa_record.seq;
                }
            }
            {
                struct timespec pause = {0, CPA_POLL_NS};
                (void)nanosleep(&pause, NULL);
            }
            continue;
        }

        if (app->mode == MODE_BASELINE) {
            result = read_baseline_record(&stats, app, &event_generation,
                                          &last_seq, &held_record,
                                          &has_held_record);
        } else {
            sensor_rec_t record;
            uint32_t skipped = 0u;
            result = rb_wait_next(&record, &last_seq, &app->stop, &skipped);
            if (result == 0) {
                alarm_state_t alarm;
                shared_state_get(&alarm);
                record.risk = alarm.risk;
                if (skipped != 0u) {
                    p1_log_emit("uplink", "MSG_REJ", record.seq, skipped,
                                last_seq, "ring-buffer sequence gap");
                }
                (void)send_record(&stats, &record);
            }
        }
        if (result < 0) {
            p1_runtime_fail(errno == 0 ? EIO : errno);
            break;
        }
        wd_kick(WD_UPLINK);
    }

    if (has_held_record) {
        (void)send_record(&stats, &held_record);
    }
    if (stats.coid != -1) (void)name_close(stats.coid);
    fprintf(stderr,
        "UPLINK_SUMMARY sent=%llu accepted=%llu rejected=%llu replayed=%llu "
        "timeouts=%llu disconnects=%llu out_of_order=%llu stale_drops=%llu "
        "\n",
        (unsigned long long)stats.sent, (unsigned long long)stats.accepted,
        (unsigned long long)stats.rejected, (unsigned long long)stats.replayed,
        (unsigned long long)stats.timeouts, (unsigned long long)stats.disconnects,
        (unsigned long long)stats.out_of_order,
        (unsigned long long)stats.stale_drops);
    return NULL;
}
