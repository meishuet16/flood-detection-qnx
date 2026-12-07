#include "state.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
static void checked(int e) {if(e) abort();}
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
 checked(pthread_mutex_lock(&state->mutex));*out=state->view;checked(pthread_mutex_unlock(&state->mutex));return 0;
}
int broker_state_reject(broker_state_t *state,int status) {
 checked(pthread_mutex_lock(&state->mutex));rejected(&state->view,status);checked(pthread_mutex_unlock(&state->mutex));return status;
}
int broker_state_apply_snapshot(broker_state_t *state,const flood_hdr_t *h,
 const sensor_rec_t *record,broker_remaining_check_t check,void *context,
 broker_state_view_t *snapshot) {
 int slot=broker_source_index(h->src_id);
 if(slot<0) return broker_state_reject(state,E_TOKEN);
 checked(pthread_mutex_lock(&state->mutex));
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
 checked(pthread_mutex_unlock(&state->mutex));return status;
}

int broker_state_apply(broker_state_t *state,const flood_hdr_t *h,
 const sensor_rec_t *record,broker_remaining_check_t check,void *context) {
 return broker_state_apply_snapshot(state,h,record,check,context,NULL);
}
