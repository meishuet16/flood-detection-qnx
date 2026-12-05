#include "p1_cpb.h"

#include "ringbuf.h"

#include <errno.h>
#include <stdatomic.h>
#include <sys/neutrino.h>

#define CPB_SPLIT_DELAY_NS 2000000ul

typedef struct {
    _Atomic uint32_t seq_level;
    _Atomic uint32_t seq_rain;
    _Atomic uint64_t sample_ts_ns;
    _Atomic int32_t level_mm;
    _Atomic int32_t rain_um_h;
    _Atomic int32_t flow_mlps;
    _Atomic int16_t temp_dc;
    _Atomic uint16_t hum_dpct;
    _Atomic uint16_t quality;
} cpb_latest_t;

static cpb_latest_t latest;

void p1_cpb_init(void)
{
    atomic_init(&latest.seq_level, 0u);
    atomic_init(&latest.seq_rain, 0u);
    atomic_init(&latest.sample_ts_ns, 0u);
    atomic_init(&latest.level_mm, 0);
    atomic_init(&latest.rain_um_h, 0);
    atomic_init(&latest.flow_mlps, 0);
    atomic_init(&latest.temp_dc, 0);
    atomic_init(&latest.hum_dpct, 0u);
    atomic_init(&latest.quality, 0u);
}

int p1_cpb_publish_split(const sensor_rec_t *record)
{
    if (record == NULL || record->seq == 0u) {
        errno = EINVAL;
        return -1;
    }

    atomic_store_explicit(&latest.seq_level, 0u, memory_order_release);
    atomic_store_explicit(&latest.sample_ts_ns, record->sample_ts_ns,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.level_mm, record->level_mm,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.flow_mlps, record->flow_mlps,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.temp_dc, record->temp_dc,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.hum_dpct, record->hum_dpct,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.quality, record->quality,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.seq_level, record->seq, memory_order_release);
    if (rb_signal_event() != 0) {
        return -1;
    }

    (void)nanospin_ns(CPB_SPLIT_DELAY_NS);

    atomic_store_explicit(&latest.rain_um_h, record->rain_um_h,
                          memory_order_relaxed);
    atomic_store_explicit(&latest.seq_rain, record->seq, memory_order_release);
    if (rb_signal_event() != 0) {
        return -1;
    }
    return 0;
}

int p1_cpb_snapshot(sensor_rec_t *record, uint32_t *seq_level,
                    uint32_t *seq_rain)
{
    uint32_t level_before;
    uint32_t rain_before;
    uint32_t level_after;
    uint32_t rain_after;

    if (record == NULL || seq_level == NULL || seq_rain == NULL) {
        errno = EINVAL;
        return -1;
    }
    level_before = atomic_load_explicit(&latest.seq_level, memory_order_acquire);
    rain_before = atomic_load_explicit(&latest.seq_rain, memory_order_acquire);
    record->sample_ts_ns = atomic_load_explicit(&latest.sample_ts_ns,
                                                memory_order_relaxed);
    record->level_mm = atomic_load_explicit(&latest.level_mm,
                                            memory_order_relaxed);
    record->rain_um_h = atomic_load_explicit(&latest.rain_um_h,
                                             memory_order_relaxed);
    record->flow_mlps = atomic_load_explicit(&latest.flow_mlps,
                                             memory_order_relaxed);
    record->temp_dc = atomic_load_explicit(&latest.temp_dc,
                                          memory_order_relaxed);
    record->hum_dpct = atomic_load_explicit(&latest.hum_dpct,
                                           memory_order_relaxed);
    record->quality = atomic_load_explicit(&latest.quality,
                                          memory_order_relaxed);
    level_after = atomic_load_explicit(&latest.seq_level, memory_order_acquire);
    rain_after = atomic_load_explicit(&latest.seq_rain, memory_order_acquire);
    *seq_level = level_after;
    *seq_rain = rain_after;
    record->seq = level_after;
    record->risk = 0u;
    record->pad = 0u;

    if (level_before != level_after || rain_before != rain_after ||
        level_before != rain_before || level_after != rain_after ||
        level_after == 0u) {
        return 0;
    }
    return 1;
}
