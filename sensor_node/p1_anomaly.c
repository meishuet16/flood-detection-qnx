#include "p1_anomaly.h"

#include "flood_cfg.h"

#include <errno.h>
#include <limits.h>
#include <stdatomic.h>
#include <sys/neutrino.h>

static _Atomic int32_t pending_level = INT32_MIN;

/* Fusion only publishes the latest anomaly. This is a bounded atomic store;
   the uplink thread performs the non-blocking QNX pulse syscall later. */
int p1_anomaly_send(int32_t level_mm)
{
    atomic_store_explicit(&pending_level, level_mm, memory_order_release);
    return 0;
}

int p1_anomaly_flush(int broker_coid)
{
    int32_t level = atomic_load_explicit(&pending_level, memory_order_acquire);

    if (level == INT32_MIN) return 0;
    if (broker_coid == -1) {
        errno = ENOTCONN;
        return -1;
    }
    if (MsgSendPulse(broker_coid, SIGEV_PULSE_PRIO_INHERIT,
                     PULSE_ANOMALY, (long)level) == -1) {
        return -errno;
    }
    (void)atomic_compare_exchange_strong_explicit(&pending_level, &level,
            INT32_MIN, memory_order_acq_rel, memory_order_acquire);
    return 1;
}

int p1_anomaly_close(void)
{
    return 0;
}
