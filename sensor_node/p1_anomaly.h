#ifndef SENSOR_NODE_P1_ANOMALY_H
#define SENSOR_NODE_P1_ANOMALY_H

#include <stdint.h>

int p1_anomaly_send(int32_t level_mm);
/* Sends one queued anomaly pulse on the uplink-owned broker connection. */
int p1_anomaly_flush(int broker_coid);
int p1_anomaly_close(void);

#endif
