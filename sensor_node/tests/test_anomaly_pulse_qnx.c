#include "../p1_anomaly.h"
#include "flood_cfg.h"
#include "flood_msg.h"
#include "rt_util.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

static name_attach_t *broker;
static _Atomic int received_count;
static _Atomic int received_codes[2];
static _Atomic long received_values[2];

static void *fake_broker(void *unused)
{
    (void)unused;

    for (int i = 0; i < 2; ++i) {
        struct _pulse pulse;
        if (MsgReceivePulse(broker->chid, &pulse, sizeof(pulse), NULL) == -1) {
            atomic_store_explicit(&received_count, -1, memory_order_release);
            return NULL;
        }
        atomic_store_explicit(&received_values[i], pulse.value.sival_long,
                              memory_order_relaxed);
        atomic_store_explicit(&received_codes[i], pulse.code,
                              memory_order_relaxed);
        atomic_store_explicit(&received_count, i + 1, memory_order_release);
    }
    return NULL;
}

int main(void)
{
    pthread_t receiver;
    int coid;
    int error;
    uint64_t sample_ts_ns;
    uint32_t sent_seq = 0u;
    int32_t sent_level = 0;

    broker = name_attach(NULL, BROKER_NAME, 0u);
    if (broker == NULL) {
        printf("FAIL fake broker attach errno=%d\n", errno);
        return 1;
    }
    error = pthread_create(&receiver, NULL, fake_broker, NULL);
    if (error != 0) {
        (void)name_detach(broker, 0u);
        printf("FAIL fake broker thread error=%d\n", error);
        return 1;
    }
    coid = name_open(BROKER_NAME, 0);
    if (rt_now_ns(&sample_ts_ns) != 0 || coid == -1 ||
        p1_anomaly_send(7u, 2345, sample_ts_ns) != 0) {
        puts("FAIL anomaly pulse queue setup");
        return 1;
    }
    p1_anomaly_record_accepted(7u);
    if (p1_anomaly_flush(coid, &sent_seq, &sent_level) != 1 ||
        pthread_join(receiver, NULL) != 0) {
        if (coid != -1) (void)name_close(coid);
        (void)p1_anomaly_close();
        (void)name_detach(broker, 0u);
        puts("FAIL anomaly pulse send or receive");
        return 1;
    }
    uint64_t packed = ((uint64_t)7u << 32) | 2345u;
    uint64_t actual_packed = (uint64_t)atomic_load_explicit(
        &received_values[1], memory_order_relaxed);
    if (atomic_load_explicit(&received_count, memory_order_acquire) != 2 ||
        atomic_load_explicit(&received_codes[0], memory_order_relaxed) !=
            PULSE_ANOMALY ||
        atomic_load_explicit(&received_values[0], memory_order_relaxed) !=
            2345 ||
        atomic_load_explicit(&received_codes[1], memory_order_relaxed) !=
            PULSE_ANOMALY_SEQ || actual_packed != packed || sent_seq != 7u ||
        sent_level != 2345) {
        printf("FAIL anomaly codes=%d,%d values=%ld,%ld count=%d\n",
               atomic_load_explicit(&received_codes[0], memory_order_relaxed),
               atomic_load_explicit(&received_codes[1], memory_order_relaxed),
               atomic_load_explicit(&received_values[0], memory_order_relaxed),
               atomic_load_explicit(&received_values[1], memory_order_relaxed),
               atomic_load_explicit(&received_count, memory_order_relaxed));
        (void)name_close(coid);
        (void)p1_anomaly_close();
        (void)name_detach(broker, 0u);
        return 1;
    }
    if (name_close(coid) != 0 || p1_anomaly_close() != 0 ||
        name_detach(broker, 0u) != 0) {
        puts("FAIL anomaly pulse cleanup");
        return 1;
    }
    if (rt_now_ns(&sample_ts_ns) != 0 ||
        p1_anomaly_send(8u, 2345, sample_ts_ns - STALE_NS - 1u) != 0) {
        puts("FAIL stale anomaly setup");
        return 1;
    }
    p1_anomaly_record_accepted(8u);
    if (p1_anomaly_flush(0, &sent_seq, &sent_level) != 0) {
        puts("FAIL stale anomaly was not discarded");
        return 1;
    }
    if (p1_anomaly_close() != 0 || rt_now_ns(&sample_ts_ns) != 0) {
        puts("FAIL anomaly queue reset");
        return 1;
    }
    for (uint32_t seq = 1u; seq <= 32u; ++seq) {
        if (p1_anomaly_send(seq, 2345, sample_ts_ns) != 0) {
            puts("FAIL anomaly queue filled before its bound");
            (void)p1_anomaly_close();
            return 1;
        }
    }
    errno = 0;
    if (p1_anomaly_send(33u, 2345, sample_ts_ns) != -1 || errno != ENOSPC) {
        puts("FAIL anomaly queue did not reject overflow");
        (void)p1_anomaly_close();
        return 1;
    }
    (void)p1_anomaly_close();
    puts("PASS anomaly pulse delivered to fake QNX broker");
    return 0;
}
