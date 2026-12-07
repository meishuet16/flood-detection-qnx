/* P2-09 acceptance: a thread started with the wrong priority must be
 * reported as an error by the start-up self-test, and a correct one must
 * pass. Uses the same p1_thread_startup() check every sensor_node thread
 * (including actuator / watchdog / cpa_test) calls. */

#include "p1_runtime.h"
#include "flood_cfg.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    int expected;
    int result;
} probe_t;

static void *probe(void *arg)
{
    probe_t *p = (probe_t *)arg;

    p->result = p1_thread_startup("actuator", p->expected);
    return NULL;
}

static int run_at(int actual_prio, int expected_prio)
{
    pthread_attr_t attr;
    struct sched_param param;
    pthread_t t;
    probe_t p = {expected_prio, -1};

    (void)pthread_attr_init(&attr);
    (void)pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    (void)pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    param.sched_priority = actual_prio;
    (void)pthread_attr_setschedparam(&attr, &param);
    if (pthread_create(&t, &attr, probe, &p) != 0) return -1;
    (void)pthread_join(t, NULL);
    (void)pthread_attr_destroy(&attr);
    return p.result;
}

int main(void)
{
    int good = run_at(PRIO_ACTUATOR, PRIO_ACTUATOR);
    int bad = run_at(PRIO_ACTUATOR - 9, PRIO_ACTUATOR); /* deliberately wrong */
    int pass = good == 0 && bad == EPROTO && p1_runtime_error() == EPROTO;

    fprintf(stderr, "%s selftest correct_prio_result=%d wrong_prio_result=%d runtime_error=%d\n",
            pass ? "PASS" : "FAIL", good, bad, p1_runtime_error());
    return pass ? 0 : 1;
}
