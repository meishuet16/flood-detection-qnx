#include "p1_anomaly.h"

#include "flood_cfg.h"
#include "flood_msg.h"

#include <errno.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

static int broker_connection = -1;

int p1_anomaly_send(int32_t level_mm)
{
    if (broker_connection == -1) {
        broker_connection = name_open(BROKER_NAME, 0);
        if (broker_connection == -1) {
            return -errno;
        }
    }
    if (MsgSendPulse(broker_connection, SIGEV_PULSE_PRIO_INHERIT,
                     PULSE_ANOMALY, (long)level_mm) == -1) {
        int error = errno;
        (void)name_close(broker_connection);
        broker_connection = -1;
        return -error;
    }
    return 0;
}

int p1_anomaly_close(void)
{
    int error;

    if (broker_connection == -1) {
        return 0;
    }
    if (name_close(broker_connection) == -1) {
        error = errno;
        broker_connection = -1;
        return -error;
    }
    broker_connection = -1;
    return 0;
}
