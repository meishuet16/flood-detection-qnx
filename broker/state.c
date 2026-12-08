#include "state.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static void checked(int e) {if(e) abort();}
static _Thread_local uint64_t lock_scope_ns;
static _Thread_local uint64_t lock_started_ns;
static _Thread_local int lock_clock_started;
static _Thread_local int lock_clock_failed;
#ifdef P3_STATE_TEST_HOOKS
static _Thread_local int test_clock_failure_after=-1;
void broker_state_test_fail_clock_after(unsigned successful_reads) {
 test_clock_failure_after=(int)successful_reads;
}
#endif
static int monotonic(uint64_t *ns) {
 if(!ns) return EINVAL;
#ifdef P3_STATE_TEST_HOOKS
 if(test_clock_failure_after==0) {test_clock_failure_after=-1;return EIO;}
 if(test_clock_failure_after>0) --test_clock_failure_after;
#endif
 struct timespec t;
 if(clock_gettime(CLOCK_MONOTONIC,&t)==-1) return errno;
 *ns=(uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;
 return 0;
}
static void state_lock(broker_state_t *state) {
 lock_clock_started=monotonic(&lock_started_ns)==0;
 if(!lock_clock_started) lock_clock_failed=1;
 checked(pthread_mutex_lock(&state->mutex));
}
static void state_unlock(broker_state_t *state) {
 checked(pthread_mutex_unlock(&state->mutex));
 uint64_t ended_ns=0;
 int clock_error=monotonic(&ended_ns);
 if(lock_clock_started && !clock_error && ended_ns>=lock_started_ns)
  lock_scope_ns+=ended_ns-lock_started_ns;
 else lock_clock_failed=1;
 lock_clock_started=0;
}
void broker_lock_timing_reset(void) {lock_scope_ns=0;lock_clock_started=0;lock_clock_failed=0;}
uint64_t broker_lock_timing_ns(void) {return lock_scope_ns;}
int broker_lock_timing_available(void) {return !lock_clock_failed;}
int broker_source_index(uint16_t source) {
 switch(source) {case SRC_SENSOR:return 0;case SRC_ACTUATOR:return 1;
 case SRC_TELEMETRY:return 2;case SRC_HARNESS:return 3;default:return -1;}
}
int broker_state_init(broker_state_t *state) {
 if(!state) return EINVAL;
 memset(&state->view,0,sizeof(state->view));pthread_mutexattr_t a;
 int e=pthread_mutexattr_init(&a);if(e) return e;
 e=pthread_mutexattr_setprotocol(&a,PTHREAD_PRIO_INHERIT);
 if(!e) e=pthread_mutex_init(&state->mutex,&a);
 int cleanup=pthread_mutexattr_destroy(&a);return e ? e:cleanup;
}
int broker_state_destroy(broker_state_t *state) {return pthread_mutex_destroy(&state->mutex);}
static void rejected(broker_state_view_t *v,int status) {
 if(status<=E_VERSION && status>=E_POLICY) {++v->rejected;++v->reject_code[-status-1];}
}
int broker_state_read(broker_state_t *state,broker_state_view_t *out) {
 if(!state || !out) return EINVAL;
 state_lock(state);*out=state->view;state_unlock(state);return 0;
}
int broker_state_reject(broker_state_t *state,int status) {
 state_lock(state);rejected(&state->view,status);state_unlock(state);return status;
}
int broker_state_apply_snapshot(broker_state_t *state,const flood_hdr_t *h,
 const sensor_rec_t *record,broker_remaining_check_t check,void *context,
 broker_state_view_t *snapshot) {
 int slot=broker_source_index(h->src_id);
 if(slot<0) return broker_state_reject(state,E_TOKEN);
 state_lock(state);
 broker_state_view_t *v=&state->view;int status=0;
 if(h->seq<=v->high_seq[slot]) {
  status=E_REPLAY;
  if(v->high_seq[slot]) {if(h->seq==v->high_seq[slot]) ++v->duplicates;else ++v->out_of_order;}
 } else if(check) status=check(h,record,context);
 if(!status) {
  v->high_seq[slot]=h->seq;++v->accepted;
  if(h->kind==MSG_SENSOR && record) {v->latest=*record;v->has_sensor=1;}
 } else rejected(v,status);
 if(snapshot) *snapshot=*v;
 state_unlock(state);return status;
}

int broker_state_apply(broker_state_t *state,const flood_hdr_t *h,
 const sensor_rec_t *record,broker_remaining_check_t check,void *context) {
 return broker_state_apply_snapshot(state,h,record,check,context,NULL);
}
