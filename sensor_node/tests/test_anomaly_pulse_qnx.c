#include "../p1_anomaly.h"
#include "flood_cfg.h"
#include "flood_msg.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

static name_attach_t *broker;
static _Atomic int received_code = -1;
static _Atomic int received_value;

static void *fake_broker(void *unused)
{
    struct _pulse pulse;
    (void)unused;

    if (MsgReceivePulse(broker->chid, &pulse, sizeof(pulse), NULL) == -1) {
        atomic_store_explicit(&received_code, -2, memory_order_release);
        return NULL;
    }
    atomic_store_explicit(&received_value, pulse.value.sival_int,
                          memory_order_relaxed);
    atomic_store_explicit(&received_code, pulse.code, memory_order_release);
    return NULL;
}

int main(void)
{
    pthread_t receiver;
    int coid;
    int error;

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
    if (coid == -1 || p1_anomaly_send(2345) != 0 ||
        p1_anomaly_flush(coid) != 1 || pthread_join(receiver, NULL) != 0) {
        if (coid != -1) (void)name_close(coid);
        (void)p1_anomaly_close();
        (void)name_detach(broker, 0u);
        puts("FAIL anomaly pulse send or receive");
        return 1;
    }
    if (atomic_load_explicit(&received_code, memory_order_acquire) !=
            PULSE_ANOMALY ||
        atomic_load_explicit(&received_value, memory_order_relaxed) != 2345) {
        printf("FAIL anomaly pulse code=%d value=%d\n",
               atomic_load_explicit(&received_code, memory_order_relaxed),
               atomic_load_explicit(&received_value, memory_order_relaxed));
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
    puts("PASS anomaly pulse delivered to fake QNX broker");
    return 0;
}
