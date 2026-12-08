#ifndef BROKER_STATE_H
#define BROKER_STATE_H
#include "flood_msg.h"
#include <pthread.h>
#define BROKER_SOURCE_COUNT 4u
/* Private in-process state, NOT a telemetry wire ABI. */
typedef struct {
 uint32_t high_seq[BROKER_SOURCE_COUNT];
 sensor_rec_t latest;
 int has_sensor;
 uint64_t accepted,rejected,reject_code[8],duplicates,out_of_order;
} broker_state_view_t;
typedef struct {pthread_mutex_t mutex;broker_state_view_t view;} broker_state_t;
typedef int (*broker_remaining_check_t)(const flood_hdr_t *,const sensor_rec_t *,void *);
int broker_source_index(uint16_t source);
int broker_state_init(broker_state_t *state);
int broker_state_destroy(broker_state_t *state);
int broker_state_read(broker_state_t *state,broker_state_view_t *out);
int broker_state_reject(broker_state_t *state,int status);
/* Caller has already completed structural+token validation. Remaining check is
 * pure bounded arithmetic/policy: no IPC, clocks, allocation, formatting or logs.
 * Replay check, remaining validation and final update are one short transaction.
 * 0 means accepted; negative frozen code means rejected; positive errno means an
 * unsupported operation/transport failure that does not advance acceptance. */
int broker_state_apply(broker_state_t *state,const flood_hdr_t *h,
 const sensor_rec_t *record,broker_remaining_check_t check,void *context);
int broker_state_apply_snapshot(broker_state_t *state,const flood_hdr_t *h,
 const sensor_rec_t *record,broker_remaining_check_t check,void *context,
 broker_state_view_t *snapshot);
void broker_lock_timing_reset(void);
/* Wall span before lock acquisition through immediately after unlock. Includes
 * wait + held critical section; no clock query occurs while the mutex is held. */
uint64_t broker_lock_timing_ns(void);
/* False means a clock read failed and the measurement must not be treated as valid. */
int broker_lock_timing_available(void);
#ifdef P3_STATE_TEST_HOOKS
void broker_state_test_fail_clock_after(unsigned successful_reads);
#endif
#endif
