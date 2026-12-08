/* Local SIL fixture client. These values are not production credentials. */
#include "flood_cfg.h"
#include "crc32.h"
#include "rt_util.h"
#include "p1_uplink_adapter.h"
#include <errno.h>
#include <stdio.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/dispatch.h>
static int connection,failed;
static unsigned accepted,rejected;
static const uint32_t fixture_tokens[]={0x735431,0x735432,0x735433,0x735439};
static void seal(flood_sensor_msg_t *m) {
 if(flood_message_crc(&m->h,m->h.len ? &m->rec:NULL,m->h.len,&m->h.crc)) failed=1;
}
static flood_sensor_msg_t sensor(uint32_t seq,int32_t level) {
 uint64_t now=0;flood_sensor_msg_t m={0};sensor_rec_t r={0};
 if(rt_now_ns(&now)) failed=1;
 r.seq=seq;r.sample_ts_ns=now;r.level_mm=level;r.rain_um_h=5000;r.flow_mlps=3000;r.temp_dc=250;r.hum_dpct=700;
 if(p1_uplink_build_message(&r,0,now,&m)) failed=1;
 return m;
}
static void expect(const char *name,const void *data,size_t length,int expected) {
 uint64_t timeout=2000000000ULL;flood_reply_t reply={0};
 if(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL)==-1) {perror("TimerTimeout");failed=1;return;}
 int rc=MsgSend(connection,data,length,&reply,sizeof(reply));int actual=rc==-1 ? errno:reply.status;
 int ok=actual==expected && (expected>0 ? rc==-1:rc==0);
 if(!expected && length>=sizeof(flood_hdr_t)) {flood_hdr_t h;memcpy(&h,data,sizeof(h));ok=ok && reply.seq_ack==h.seq;}
 if(expected<0) {++rejected;ok=ok && reply.seq_ack==0;}else if(!expected) ++accepted;
 printf("CASE %s expected=%d actual=%d %s\n",name,expected,actual,ok ? "PASS":"FAIL");
 if(!ok) failed=1;
}
static void expect_enotsup(const char *name,const flood_hdr_t *header) {
 uint64_t timeout=2000000000ULL;flood_reply_t reply={0};
 if(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL)==-1) {perror("TimerTimeout");failed=1;return;}
 errno=0;int rc=MsgSend(connection,header,sizeof(*header),&reply,sizeof(reply));
 int actual=rc==-1 ? errno:0;int ok=rc==-1 && actual==ENOTSUP;
 printf("CASE %s expected_transport=ENOTSUP actual_errno=%d %s\n",name,actual,ok ? "PASS":"FAIL");
 if(!ok) failed=1;
}
typedef struct {unsigned first,ok,replay;int error;} concurrent_arg_t;
static void *concurrent_sender(void *arg) {
 concurrent_arg_t *a=arg;int co=name_open(BROKER_NAME,0);
 if(co==-1) {a->error=1;return NULL;}
 for(unsigned seq=a->first;seq<=200;seq+=2) {
  flood_sensor_msg_t m={0};sensor_rec_t rec={0};uint64_t now;
  if(rt_now_ns(&now)) {a->error=1;break;}
  rec.seq=seq;rec.sample_ts_ns=now;rec.level_mm=1000+(int32_t)seq;
  if(p1_uplink_build_message(&rec,0,now,&m)) {a->error=1;break;}
  flood_reply_t reply;uint64_t timeout=2000000000ULL;
  if(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL)==-1 || MsgSend(co,&m,sizeof(m),&reply,sizeof(reply))==-1) {a->error=1;break;}
  if(!reply.status && reply.seq_ack==seq) ++a->ok;
  else if(reply.status==E_REPLAY && !reply.seq_ack) ++a->replay;
  else {a->error=1;break;}
 }
 if(name_close(co)==-1) a->error=1;
 return NULL;
}
static int concurrent_test(void) {
 pthread_t a,b;concurrent_arg_t x={.first=1},y={.first=2};
 if(pthread_create(&a,NULL,concurrent_sender,&x)) return 1;
 if(pthread_create(&b,NULL,concurrent_sender,&y)) {pthread_join(a,NULL);return 1;}
 if(pthread_join(a,NULL) || pthread_join(b,NULL)) return 1;
 printf("CONCURRENT_STATE accepted=%u rejected=%u total=%u latest_seq=200 latest_level=1200\n",x.ok+y.ok,x.replay+y.replay,x.ok+y.ok+x.replay+y.replay);
 return x.error || y.error || x.ok+y.ok+x.replay+y.replay!=200;
}
int main(int argc,char **argv) {
 if(argc>1 && !strcmp(argv[1],"concurrent")) return concurrent_test();

 connection=name_open(BROKER_NAME,0);if(connection==-1) {perror("name_open");return 1;}
 flood_sensor_msg_t m=sensor(100,2000);expect("normal_P1_adapter",&m,sizeof(m),0);
 m=sensor(101,2101);m.h.version=2;expect("E_VERSION",&m,sizeof(m),E_VERSION);
 m=sensor(101,2101);m.h.len=0;expect("E_LEN",&m,sizeof(m),E_LEN);
 m=sensor(101,2101);m.h.crc^=1;expect("E_CRC",&m,sizeof(m),E_CRC);
 m=sensor(101,2101);m.h.token^=1;seal(&m);expect("E_TOKEN",&m,sizeof(m),E_TOKEN);
 m=sensor(100,9000);expect("duplicate",&m,sizeof(m),E_REPLAY);
 m=sensor(99,9000);expect("old_sequence",&m,sizeof(m),E_REPLAY);
 m=sensor(101,2101);m.h.ts_ns-=600000000ULL;m.rec.sample_ts_ns=m.h.ts_ns;seal(&m);expect("E_STALE",&m,sizeof(m),E_STALE);
 m=sensor(101,11000);expect("E_RANGE",&m,sizeof(m),E_RANGE);
 m=sensor(101,2101);m.h.kind=MSG_ACTUATE;m.h.len=0;seal(&m);expect("E_POLICY_ACTUATE",&m.h,sizeof(m.h),E_POLICY);
 m=sensor(101,2101);m.h.version=2;m.h.len=0;m.h.crc=0;expect("precedence_version_length_crc",&m,sizeof(m),E_VERSION);
 m=sensor(101,2101);m.h.len=0;m.h.crc=0;expect("precedence_length_crc",&m,sizeof(m),E_LEN);
 m=sensor(101,2101);m.h.crc^=1;m.h.token^=1;expect("precedence_crc_token",&m,sizeof(m),E_CRC);
 m=sensor(100,2101);m.h.token^=1;seal(&m);expect("precedence_token_replay",&m,sizeof(m),E_TOKEN);
 m=sensor(100,2101);m.h.ts_ns-=600000000ULL;m.rec.sample_ts_ns=m.h.ts_ns;seal(&m);expect("precedence_replay_stale",&m,sizeof(m),E_REPLAY);
 m=sensor(101,11000);m.h.ts_ns-=600000000ULL;m.rec.sample_ts_ns=m.h.ts_ns;seal(&m);expect("precedence_stale_range",&m,sizeof(m),E_STALE);
 m=sensor(101,2101);m.h.src_id=SRC_TELEMETRY;m.h.token=fixture_tokens[2];m.rec.risk=5;seal(&m);expect("precedence_range_policy",&m,sizeof(m),E_RANGE);
 m=sensor(101,2101);m.h.src_id=SRC_TELEMETRY;m.h.token=fixture_tokens[2];seal(&m);expect("telemetry_cannot_send_sensor",&m,sizeof(m),E_POLICY);
 m=sensor(101,2101);m.h.src_id=SRC_ACTUATOR;m.h.token=fixture_tokens[1];seal(&m);expect("no_extra_actuator_privilege",&m,sizeof(m),E_POLICY);
 m=sensor(101,2101);m.h.src_id=SRC_HARNESS;m.h.token=fixture_tokens[3];seal(&m);expect("no_extra_harness_privilege",&m,sizeof(m),E_POLICY);
 m=sensor(101,2101);m.h.src_id=99;seal(&m);expect("unknown_source",&m,sizeof(m),E_TOKEN);
 m=sensor(101,2101);expect("short_header",&m,31,E_LEN);
 unsigned char oversized[300]={0};memcpy(oversized,&m,sizeof(m));expect("receive_buffer_truncation",oversized,sizeof(oversized),E_LEN);
 m=sensor(101,2101);expect("rejected_higher_seq_not_committed",&m,sizeof(m),0);
 m=sensor(103,2103);m.h.kind=MSG_ALERT;m.h.len=0;seal(&m);
 expect_enotsup("reserved_MSG_ALERT",&m.h);
 m=sensor(104,2104);m.h.kind=MSG_HEARTBEAT;m.h.len=0;seal(&m);
 expect_enotsup("reserved_MSG_HEARTBEAT",&m.h);
 if(name_close(connection)==-1) {perror("name_close");return 1;}
 connection=name_open(BROKER_NAME,0);if(connection==-1) {perror("reconnect");return 1;}
 m=sensor(100,9000);expect("reconnect_does_not_reset_replay",&m,sizeof(m),E_REPLAY);
 m=sensor(102,2102);expect("new_record_after_reconnect",&m,sizeof(m),0);
 m=sensor(1,0);m.h.kind=MSG_TELEMETRY_REQ;m.h.src_id=SRC_TELEMETRY;m.h.token=fixture_tokens[2];m.h.len=0;seal(&m);
 expect("telemetry_short_reply",&m.h,sizeof(m.h),EMSGSIZE);
 expect("short_reply_not_accepted",&m.h,sizeof(m.h),EMSGSIZE);
 if(name_close(connection)==-1) failed=1;
 printf("EXPECTED_STATE accepted=%u rejected=%u duplicate=2 old=2 latest_seq=102 latest_level=2102\n",accepted,rejected);
 return failed ? 1:0;
}
