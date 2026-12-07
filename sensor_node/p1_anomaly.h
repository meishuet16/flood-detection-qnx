#ifndef SENSOR_NODE_P1_ANOMALY_H
#define SENSOR_NODE_P1_ANOMALY_H

#include <stdint.h>

int p1_anomaly_send(uint32_t seq, int32_t level_mm, uint64_t sample_ts_ns);
/* Mark only broker-acknowledged samples as eligible for anomaly pulses. */
void p1_anomaly_record_accepted(uint32_t seq);
void p1_anomaly_reset_accepted(void);
/* Sends bounded queued events whose exact sample was previously accepted. */
int p1_anomaly_flush(int broker_coid, uint32_t *last_seq,
                     int32_t *last_level_mm);
int p1_anomaly_close(void);

#endif
