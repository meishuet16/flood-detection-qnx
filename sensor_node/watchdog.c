/* Owner: P2. Liveness monitor for sampler / fusion / uplink (P2-08).
 *
 * Each monitored thread calls wd_kick() once per cycle (atomic add, no lock).
 * Every 250 ms (timer pulse) the watchdog compares the counters with the
 * previous tick. No change for 2 consecutive periods -> HB_MISS and the
 * system goes DEGRADED (actuator holds at least YELLOW = fail safe). */

#include "app.h"
#include "watchdog.h"
#include "shared_state.h"
#include "p1_log.h"
#include "p1_runtime.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/neutrino.h>
#include <time.h>

#include "flood_msg.h"

#define WD_MISS_LIMIT 2u

static _Atomic uint32_t heartbeat[WD_COUNT];

static const char *const wd_names[WD_COUNT] = {"sampler", "fusion", "uplink"};

void wd_init(void)
{
    int i;

    for (i = 0; i < WD_COUNT; ++i) atomic_init(&heartbeat[i], 0u);
}

void wd_kick(wd_id_t id)
{
    if ((unsigned)id < (unsigned)WD_COUNT) {
        atomic_fetch_add_explicit(&heartbeat[id], 1u, memory_order_relaxed);
    }
}

static uint64_t now_ns(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static int start_timer(int chid, int *coid, timer_t *timer)
{
    struct sigevent event;
    struct itimerspec period;

    *coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (*coid == -1) return errno;
    SIGEV_PULSE_INIT(&event, *coid, PRIO_WATCHDOG, PULSE_TIMER, 0);
    if (timer_create(CLOCK_MONOTONIC, &event, timer) == -1) return errno;
    period.it_value.tv_sec = 0;
    period.it_value.tv_nsec = (long)PERIOD_WATCHDOG_NS;
    period.it_interval = period.it_value;
    if (timer_settime(*timer, 0, &period, NULL) == -1) {
        int error = errno;
        (void)timer_delete(*timer); /* do not leak the timer on setup failure */
        return error;
    }
    return 0;
}

void *watchdog_thread(void *arg)
{
    app_cfg_t *app = (app_cfg_t *)arg;
    uint32_t last[WD_COUNT];
    unsigned missed[WD_COUNT] = {0u};
    int reported[WD_COUNT] = {0};
    int degraded = 0;
    int chid;
    int coid = -1;
    timer_t timer;
    int timer_ok = 0;
    uint64_t ticks = 0u;
    uint64_t exec_max_ns = 0u;
    int i;
    int error;

    if (app == NULL || p1_thread_startup("watchdog", PRIO_WATCHDOG) != 0) {
        return NULL;
    }
    chid = ChannelCreate(_NTO_CHF_PRIVATE);
    if (chid == -1) {
        p1_runtime_fail(errno);
        return NULL;
    }
    error = start_timer(chid, &coid, &timer);
    if (error != 0) {
        fprintf(stderr, "WATCHDOG_FAIL timer errno=%d\n", error);
        p1_runtime_fail(error);
        goto cleanup;
    }
    timer_ok = 1;
    for (i = 0; i < WD_COUNT; ++i) {
        last[i] = atomic_load_explicit(&heartbeat[i], memory_order_relaxed);
    }

    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        struct _pulse pulse;
        uint64_t start;
        uint64_t spent;
        int all_alive = 1;

        if (MsgReceivePulse(chid, &pulse, sizeof(pulse), NULL) == -1) {
            if (errno == EINTR) continue;
            p1_runtime_fail(errno);
            break;
        }
        if (pulse.code != PULSE_TIMER) continue;
        start = now_ns();
        ++ticks;

        for (i = 0; i < WD_COUNT; ++i) {
            uint32_t value =
                atomic_load_explicit(&heartbeat[i], memory_order_relaxed);
            if (value == last[i]) {
                ++missed[i];
            } else {
                missed[i] = 0u;
                reported[i] = 0;
            }
            last[i] = value;
            if (missed[i] >= WD_MISS_LIMIT) {
                all_alive = 0;
                if (!reported[i]) {
                    reported[i] = 1;
                    p1_log_emit("watchdog", "HB_MISS", 0u, i,
                                (int64_t)missed[i], wd_names[i]);
                    fprintf(stderr, "\033[33mWATCHDOG HB_MISS thread=%s\033[0m\n",
                            wd_names[i]);
                }
            }
        }

        if (!all_alive && !degraded) {
            degraded = 1;
            shared_state_set_degraded(1);
            p1_log_emit("watchdog", "STATE", 0u, RISK_DEGRADED, 1,
                        "watchdog degraded");
        } else if (all_alive && degraded) {
            degraded = 0;
            shared_state_set_degraded(0);
            p1_log_emit("watchdog", "STATE", 0u, RISK_DEGRADED, 0,
                        "heartbeats recovered");
            fprintf(stderr, "WATCHDOG heartbeats recovered\n");
        }

        spent = now_ns() - start;
        if (spent > exec_max_ns) exec_max_ns = spent;
    }

    fprintf(stderr, "WATCHDOG_SUMMARY ticks=%llu exec_max_ns=%llu budget_ns=1000000\n",
            (unsigned long long)ticks, (unsigned long long)exec_max_ns);
    p1_log_emit("watchdog", "WCET", 0u, (int64_t)exec_max_ns, (int64_t)ticks,
                "watchdog max exec ns, ticks");

cleanup:
    if (timer_ok) (void)timer_delete(timer);
    if (coid != -1) (void)ConnectDetach(coid);
    (void)ChannelDestroy(chid);
    return NULL;
}
