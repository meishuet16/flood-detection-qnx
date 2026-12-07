#ifndef SENSOR_NODE_WATCHDOG_H
#define SENSOR_NODE_WATCHDOG_H

/* Owner: P2. Contract from file 01, Section 3.7. */

typedef enum { WD_SAMPLER = 0, WD_FUSION, WD_UPLINK, WD_COUNT } wd_id_t;

void wd_init(void);        /* main.c, before threads start */
void wd_kick(wd_id_t id);  /* lock-free (C11 atomic add); once per cycle */

#endif
