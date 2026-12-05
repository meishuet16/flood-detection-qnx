#ifndef SENSOR_NODE_P1_CPA_SYNC_H
#define SENSOR_NODE_P1_CPA_SYNC_H

/* Private adapter for the still-unconfirmed P1/P2 CP-A semaphore contract. */
int p1_cpa_sync_init(void);
void p1_cpa_post_start(void);
int p1_cpa_try_start(void);
void p1_cpa_post_locked(void);
int p1_cpa_wait_locked(void);
void p1_cpa_sync_stop(void);
int p1_cpa_sync_destroy(void);

#endif
