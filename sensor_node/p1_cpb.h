#ifndef SENSOR_NODE_P1_CPB_H
#define SENSOR_NODE_P1_CPB_H

#include "flood_msg.h"

#include <stdint.h>

void p1_cpb_init(void);
int p1_cpb_publish_split(const sensor_rec_t *record);
/* Returns 1 for a consistent snapshot, 0 for an in-progress split, -1 on error. */
int p1_cpb_snapshot(sensor_rec_t *record, uint32_t *seq_level,
                    uint32_t *seq_rain);

#endif
