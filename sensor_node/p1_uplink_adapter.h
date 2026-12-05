#ifndef SENSOR_NODE_P1_UPLINK_ADAPTER_H
#define SENSOR_NODE_P1_UPLINK_ADAPTER_H

#include "flood_msg.h"

#include <stdint.h>

/* P3 maps the approved per-sensor token to this build-time adapter value. */
#ifndef P1_SENSOR_TOKEN_VALUE
#error "Define P1_SENSOR_TOKEN_VALUE from the approved P3 sensor token"
#endif

int p1_uplink_build_message(const sensor_rec_t *record, uint8_t risk,
                            uint64_t send_ts_ns, flood_sensor_msg_t *message);
uint32_t p1_uplink_crc32(const void *data, unsigned length, uint32_t seed);

#endif
