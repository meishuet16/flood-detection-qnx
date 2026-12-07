#include "p1_anomaly.h"

#include "flood_cfg.h"
#include "flood_msg.h"
#include "rt_util.h"

#include <errno.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/neutrino.h>

#define ANOMALY_CAPACITY 32u

typedef struct {
    uint32_t seq;
    int32_t level_mm;
    uint64_t sample_ts_ns;
} anomaly_event_t;

static anomaly_event_t pending[ANOMALY_CAPACITY];
static _Atomic uint32_t write_index;
static _Atomic uint32_t read_index;

/* Written and read only by the uplink thread. */
static uint32_t accepted[ANOMALY_CAPACITY];
static uint32_t accepted_count;
static uint32_t accepted_next;
static uint32_t accepted_high;

static int accepted_contains(uint32_t seq)
{
    for (uint32_t i = 0; i < accepted_count; ++i) {
        if (accepted[i] == seq) return 1;
    }
    return 0;
}

static long packed_pulse_value(uint32_t seq, int32_t level_mm)
{
    uint64_t packed = ((uint64_t)seq << 32) | (uint32_t)level_mm;
    long value;

    _Static_assert(sizeof(value) == sizeof(packed),
                   "sequence-bearing pulse requires a 64-bit long");
    memcpy(&value, &packed, sizeof(value));
    return value;
}

int p1_anomaly_send(uint32_t seq, int32_t level_mm, uint64_t sample_ts_ns)
{
    uint32_t head;
    uint32_t tail;

    if (seq == 0u || sample_ts_ns == 0u || level_mm < 0 ||
        level_mm > LVL_MAX_MM) {
        errno = EINVAL;
        return -1;
    }

    head = atomic_load_explicit(&write_index, memory_order_relaxed);
    tail = atomic_load_explicit(&read_index, memory_order_acquire);
    if ((uint32_t)(head - tail) >= ANOMALY_CAPACITY) {
        errno = ENOSPC;
        return -1;
    }

    pending[head % ANOMALY_CAPACITY] = (anomaly_event_t){
        .seq = seq,
        .level_mm = level_mm,
        .sample_ts_ns = sample_ts_ns
    };
    atomic_store_explicit(&write_index, head + 1u, memory_order_release);
    return 0;
}

void p1_anomaly_record_accepted(uint32_t seq)
{
    if (seq == 0u || seq <= accepted_high) return;
    accepted[accepted_next] = seq;
    accepted_next = (accepted_next + 1u) % ANOMALY_CAPACITY;
    if (accepted_count < ANOMALY_CAPACITY) ++accepted_count;
    accepted_high = seq;
}

void p1_anomaly_reset_accepted(void)
{
    accepted_count = 0u;
    accepted_next = 0u;
    accepted_high = 0u;
}

int p1_anomaly_flush(int broker_coid, uint32_t *last_seq,
                     int32_t *last_level_mm)
{
    uint32_t sent = 0u;
    uint64_t now;
    int time_error;

    if (last_seq == NULL || last_level_mm == NULL) return -EINVAL;
    *last_seq = 0u;
    *last_level_mm = 0;
    time_error = rt_now_ns(&now);
    if (time_error != 0) return time_error;

    for (;;) {
        uint32_t tail = atomic_load_explicit(&read_index,
                                              memory_order_relaxed);
        uint32_t head = atomic_load_explicit(&write_index,
                                              memory_order_acquire);
        if (tail == head) return (int)sent;

        anomaly_event_t event = pending[tail % ANOMALY_CAPACITY];
        if (event.sample_ts_ns > now ||
            now - event.sample_ts_ns > STALE_NS) {
            atomic_store_explicit(&read_index, tail + 1u,
                                  memory_order_release);
            continue;
        }
        if (!accepted_contains(event.seq)) {
            if (event.seq < accepted_high) {
                atomic_store_explicit(&read_index, tail + 1u,
                                      memory_order_release);
                continue;
            }
            return (int)sent;
        }
        if (broker_coid == -1) return -ENOTCONN;

        if (MsgSendPulse(broker_coid, SIGEV_PULSE_PRIO_INHERIT,
                         PULSE_ANOMALY, (long)event.level_mm) == -1) {
            return -errno;
        }
        if (MsgSendPulse(broker_coid, SIGEV_PULSE_PRIO_INHERIT,
                         PULSE_ANOMALY_SEQ,
                         packed_pulse_value(event.seq,
                                            event.level_mm)) == -1) {
            return -errno;
        }

        *last_seq = event.seq;
        *last_level_mm = event.level_mm;
        atomic_store_explicit(&read_index, tail + 1u, memory_order_release);
        ++sent;
    }
}

int p1_anomaly_close(void)
{
    atomic_store_explicit(&read_index, 0u, memory_order_relaxed);
    atomic_store_explicit(&write_index, 0u, memory_order_relaxed);
    p1_anomaly_reset_accepted();
    return 0;
}
