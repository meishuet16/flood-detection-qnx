#include "state.h"
#include "validate.h"
#include "p1_uplink_adapter.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
static broker_state_t state;
static int result_after_replay(const flood_hdr_t *h,const sensor_rec_t *r,void *arg) {(void)h;(void)r;return *(int *)arg;}
static void *producer(void *arg) {
 unsigned start=(unsigned)(uintptr_t)arg;
 for(unsigned seq=start;seq<=200;seq+=2) {
  sensor_rec_t rec={.seq=seq,.sample_ts_ns=1,.level_mm=(int32_t)seq};
  flood_hdr_t h={.src_id=SRC_SENSOR,.kind=MSG_SENSOR,.seq=seq};
  broker_state_view_t v;
  int status=broker_state_apply_snapshot(&state,&h,&rec,NULL,NULL,&v);assert(status==0 || status==E_REPLAY);
  assert(v.high_seq[0]>=seq && v.accepted+v.rejected>=seq/2);
  assert(v.has_sensor && v.latest.seq==v.high_seq[0] && v.latest.level_mm==(int32_t)v.latest.seq);
 }
 return NULL;
}
int main(void) {
 assert(broker_state_init(&state)==0);
 broker_state_view_t v;assert(broker_state_read(&state,&v)==0 && !v.has_sensor && !v.accepted);
 sensor_rec_t empty={0};assert(!memcmp(&v.latest,&empty,sizeof(empty)));
 broker_tokens_t tokens={{0x735431,2,3,9}};
 sensor_rec_t rec={.seq=10,.sample_ts_ns=1,.level_mm=10};flood_sensor_msg_t msg;
 assert(p1_uplink_build_message(&rec,0,2,&msg)==0);
 assert(broker_validate_token(&msg.h,&tokens)==0);
 msg.h.token^=1;assert(broker_validate_token(&msg.h,&tokens)==E_TOKEN);msg.h.token^=1;
 msg.h.src_id=99;assert(broker_validate_token(&msg.h,&tokens)==E_TOKEN);msg.h.src_id=SRC_SENSOR;
 assert(broker_state_apply(&state,&msg.h,&rec,NULL,NULL)==0);
 assert(broker_state_apply(&state,&msg.h,&rec,NULL,NULL)==E_REPLAY);
 msg.h.seq=9;assert(broker_state_apply(&state,&msg.h,&rec,NULL,NULL)==E_REPLAY);
 msg.h.seq=1000;int denied=E_POLICY;
 assert(broker_state_apply(&state,&msg.h,&rec,result_after_replay,&denied)==E_POLICY);
 assert(broker_state_read(&state,&v)==0 && v.high_seq[0]==10 && v.latest.seq==10 && v.accepted==1);
 assert(v.duplicates==1 && v.out_of_order==1 && v.reject_code[4]==2 && v.reject_code[7]==1);
#ifdef P3_STATE_TEST_HOOKS
 /* A failed measurement clock must not abort or interrupt a state transaction. */
 broker_state_view_t before_failure=v;
 broker_lock_timing_reset();broker_state_test_fail_clock_after(0);
 rec.seq=11;rec.sample_ts_ns=11;msg.h.seq=11;
 assert(broker_state_apply(&state,&msg.h,&rec,NULL,NULL)==0);
 assert(!broker_lock_timing_available());
 assert(broker_state_read(&state,&v)==0 && v.high_seq[0]==11 && v.latest.seq==11);
 assert(!memcmp(&before_failure.latest,&(sensor_rec_t){.seq=10,.sample_ts_ns=1,.level_mm=10},sizeof(sensor_rec_t)));
 broker_lock_timing_reset();broker_state_test_fail_clock_after(1);
 rec.seq=12;rec.sample_ts_ns=12;msg.h.seq=12;
 assert(broker_state_apply(&state,&msg.h,&rec,NULL,NULL)==0);
 assert(!broker_lock_timing_available());
 assert(broker_state_read(&state,&v)==0 && v.high_seq[0]==12 && v.latest.seq==12);
 broker_lock_timing_reset();
#endif
 /* Connection teardown does not invoke any ledger reset. Only process-lifetime
  * initialization resets state; no persistence is silently invented. */
 assert(broker_state_destroy(&state)==0 && broker_state_init(&state)==0);
 pthread_t a,b;assert(pthread_create(&a,NULL,producer,(void *)1)==0);assert(pthread_create(&b,NULL,producer,(void *)2)==0);
 assert(pthread_join(a,NULL)==0 && pthread_join(b,NULL)==0);
 assert(broker_state_read(&state,&v)==0 && v.high_seq[0]==200 && v.latest.seq==200);
 assert(v.accepted+v.rejected==200);
 assert(broker_state_destroy(&state)==0);
 puts("PASS source tokens, atomic state, clock-failure tolerance, replay handling and concurrent snapshots");return 0;
}
