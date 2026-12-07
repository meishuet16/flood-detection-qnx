#include "flood_cfg.h"
#include "crc32.h"
#include "rt_util.h"
#include <assert.h>
#include "../test_assert.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <time.h>
static uint64_t now(void){uint64_t n;assert(!rt_now_ns(&n));return n;}
int main(void) {
 setvbuf(stdout,NULL,_IONBF,0);int co=name_open(BROKER_NAME,0);assert(co>=0);
 unsigned sensor_seq=0,query_seq=0,success=0,timeouts=0,failures=0,violations=0;uint64_t start=now();
 puts("CLIENT_TIMING,index,kind,seq,response_ns,status");
 for(unsigned i=0;i<600;++i) {
  flood_sensor_msg_t m={0};int telemetry=i%10==9;
  assert(!rt_set_sched(SCHED_FIFO,telemetry ? 10:15));
  m.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=telemetry ? MSG_TELEMETRY_REQ:MSG_SENSOR,.src_id=telemetry ? SRC_TELEMETRY:SRC_SENSOR,.seq=telemetry ? ++query_seq:++sensor_seq,.token=telemetry ? 0x735433:0x735431,.ts_ns=now(),.len=telemetry ? 0:sizeof(m.rec)};
  m.rec=(sensor_rec_t){.sample_ts_ns=m.h.ts_ns,.seq=m.h.seq,.level_mm=(int32_t)m.h.seq,.risk=0};assert(!flood_message_crc(&m.h,telemetry ? NULL:&m.rec,m.h.len,&m.h.crc));
  flood_telemetry_reply_t r={0};uint64_t timeout=100000000ULL;
  assert(!TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL));
  uint64_t begin=now();int rc=MsgSend(co,&m,sizeof(m.h)+m.h.len,&r,telemetry ? sizeof(r):sizeof(flood_reply_t));int status=rc==-1 ? errno:r.reply.status;uint64_t elapsed=now()-begin;
  if(!rc && !status && r.reply.seq_ack==m.h.seq)++success;else {++failures;if(rc==-1 && status==ETIMEDOUT)++timeouts;}
  if(elapsed>30000000ULL)++violations;
  if(telemetry && !status){assert(r.latest_sensor.seq==sensor_seq && r.accepted==i+1 && !r.rejected && r.latest_sensor.sample_ts_ns<=r.snapshot_ts_ns);}
  printf("CLIENT_TIMING,%u,%u,%u,%llu,%d\n",i,m.h.kind,m.h.seq,(unsigned long long)elapsed,status);
  uint64_t due=start+(uint64_t)(i+1)*100000000ULL;struct timespec target={(time_t)(due/1000000000ULL),(long)(due%1000000000ULL)};
  int e;do{e=clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&target,NULL);}while(e==EINTR);assert(!e);
 }
 uint64_t duration=now()-start;
 printf("LONGRUN expected=600 actual=%u failures=%u timeouts=%u response_deadline_violations=%u duration_ns=%llu sensor=%u telemetry=%u %s\n",success,failures,timeouts,violations,(unsigned long long)duration,sensor_seq,query_seq,success==600 && !failures && !violations && duration>=60000000000ULL ? "PASS":"FAIL");
 assert(!name_close(co));return success!=600 || failures || violations || duration<60000000000ULL;
}
