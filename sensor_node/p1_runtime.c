#include "p1_runtime.h"

#include "flood_cfg.h"
#include "flood_msg.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/neutrino.h>
#include <unistd.h>

static int channel_id = -1;
static int connection_id = -1;
static _Atomic int runtime_error_code;
static _Atomic unsigned int startup_check_count;

int p1_runtime_create_channel(void)
{
    if (channel_id != -1) {
        return -EALREADY;
    }
    channel_id = ChannelCreate(0);
    if (channel_id == -1) {
        return -errno;
    }
    connection_id = ConnectAttach(ND_LOCAL_NODE, getpid(), channel_id,
                                  _NTO_SIDE_CHANNEL, 0);
    if (connection_id == -1) {
        int error = errno;
        (void)ChannelDestroy(channel_id);
        channel_id = -1;
        return -error;
    }
    return 0;
}

int p1_runtime_channel_id(void)
{
    return channel_id;
}

int p1_runtime_connection_id(void)
{
    return connection_id;
}

int p1_runtime_request_shutdown(void)
{
    if (connection_id == -1) {
        return -ENOTCONN;
    }
    if (MsgSendPulse(connection_id, PRIO_SAMPLER,
                     PULSE_SHUTDOWN, 0) == -1) {
        return -errno;
    }
    return 0;
}

int p1_runtime_destroy_channel(void)
{
    int result = 0;

    if (connection_id != -1 && ConnectDetach(connection_id) == -1) {
        result = -errno;
    }
    connection_id = -1;
    if (channel_id != -1 && ChannelDestroy(channel_id) == -1 && result == 0) {
        result = -errno;
    }
    channel_id = -1;
    return result;
}

int p1_thread_startup(const char *role, int expected_priority)
{
    int policy;
    struct sched_param actual;
    int error;
    int result = 0;

    if (ThreadCtl(_NTO_TCTL_RUNMASK, (void *)(uintptr_t)CPU_RUNMASK) == -1) {
        error = errno;
        fprintf(stderr, "THREAD_START_FAIL role=%s operation=runmask errno=%d\n",
                role, error);
        p1_runtime_fail(error);
        result = error;
        goto complete;
    }
    error = pthread_getschedparam(pthread_self(), &policy, &actual);
    if (error != 0) {
        fprintf(stderr, "THREAD_START_FAIL role=%s operation=sched errno=%d\n",
                role, error);
        p1_runtime_fail(error);
        result = error;
        goto complete;
    }
    fprintf(stderr,
            "THREAD_START role=%s policy=%s priority=%d expected=%d runmask=0x%llx\n",
            role, policy == SCHED_FIFO ? "SCHED_FIFO" :
                  policy == SCHED_RR ? "SCHED_RR" : "SCHED_OTHER",
            actual.sched_priority, expected_priority,
            (unsigned long long)CPU_RUNMASK);
    if (policy != SCHED_FIFO || actual.sched_priority != expected_priority) {
        p1_runtime_fail(EPROTO);
        result = EPROTO;
    }

complete:
    atomic_fetch_add_explicit(&startup_check_count, 1u, memory_order_release);
    return result;
}

unsigned int p1_runtime_startup_checks(void)
{
    return atomic_load_explicit(&startup_check_count, memory_order_acquire);
}

void p1_runtime_fail(int error)
{
    int expected = 0;

    if (error <= 0) {
        error = EIO;
    }
    (void)atomic_compare_exchange_strong_explicit(&runtime_error_code,
                                                   &expected, error,
                                                   memory_order_release,
                                                   memory_order_relaxed);
}

int p1_runtime_error(void)
{
    return atomic_load_explicit(&runtime_error_code, memory_order_acquire);
}
