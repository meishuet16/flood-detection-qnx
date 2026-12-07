#include "flood_msg.h"
#include "crc32.h"
#include "rt_util.h"
#include <assert.h>
#include "../test_assert.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
static uint32_t seq;
static uint64_t sample;
static void sensor(int co,uint32_t n,int bad) {
 flood_sensor_msg_t m={0};m.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_SENSOR,.src_id=SRC_SENSOR,.seq=n,.token=0x735431,.len=sizeof(m.rec)};
 assert(!rt_now_ns(&m.h.ts_ns));m.rec=(sensor_rec_t){.sample_ts_ns=m.h.ts_ns,.seq=n,.level_mm=(int32_t)n,.risk=1};
 if(bad)m.rec.level_mm=10001;
 assert(!flood_message_crc(&m.h,&m.rec,sizeof(m.rec),&m.h.crc));flood_reply_t r={0};
 assert(MsgSend(co,&m,sizeof(m),&r,sizeof(r))==0 && r.status==(bad ? E_RANGE:0));
 if(!bad)sample=m.rec.sample_ts_ns;
}
static flood_telemetry_reply_t query(int co) {
 flood_hdr_t h={.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_TELEMETRY_REQ,.src_id=SRC_TELEMETRY,.seq=++seq,.token=0x735433};
 assert(!rt_now_ns(&h.ts_ns));assert(!flood_message_crc(&h,NULL,0,&h.crc));
 flood_telemetry_reply_t r;memset(&r,0xa5,sizeof(r));
 assert(MsgSend(co,&h,sizeof(h),&r,sizeof(r))==0);
 assert(!r.reply.status && r.reply.seq_ack==seq && r.snapshot_bytes==176 && r.snapshot_version==1);
 assert(!r.reserved0 && !r.reserved1 && r.snapshot_ts_ns>=h.ts_ns && r.high_seq[2]==seq);
 uint64_t total=0;for(int i=0;i<8;++i)total+=r.rejected_by_code[i];assert(total==r.rejected);
 if(r.has_sensor) assert(r.latest_sensor.seq==r.high_seq[0] && r.latest_sensor.level_mm==(int32_t)r.latest_sensor.seq);
 return r;
}
static void *producer(void *unused) {
 (void)unused;int co=name_open(BROKER_NAME,0);assert(co>=0);
 for(unsigned i=2;i<=201;++i)sensor(co,i,0);
 assert(!name_close(co));return NULL;
}
int main(void) {
 assert(!rt_set_sched(SCHED_FIFO,10));int co=name_open(BROKER_NAME,0);assert(co>=0);
 flood_telemetry_reply_t r=query(co);sensor_rec_t empty={0};
 assert(!r.has_sensor && !memcmp(&r.latest_sensor,&empty,sizeof(empty)) && r.accepted==1 && !r.rejected);
 puts("CASE before_first_sensor expected=UNKNOWN actual=UNKNOWN PASS");
 sensor(co,1,0);r=query(co);assert(r.has_sensor && r.latest_sensor.seq==1 && r.latest_sensor.sample_ts_ns==sample && r.accepted==3);
 sensor(co,500,1);r=query(co);assert(r.latest_sensor.seq==1 && r.rejected==1 && r.rejected_by_code[-E_RANGE-1]==1 && r.accepted==4);
 puts("CASE accepted_snapshot_and_rejected_nonreplacement expected=coherent actual=coherent PASS");
 pthread_t thread;assert(!pthread_create(&thread,NULL,producer,NULL));
 uint64_t begin,end;assert(!rt_now_ns(&begin));
 for(int i=0;i<200;++i)r=query(co);
 assert(!rt_now_ns(&end));assert(!pthread_join(thread,NULL));
 r=query(co);assert(r.latest_sensor.seq==201 && r.high_seq[0]==201 && r.accepted==seq+201 && r.rejected==1);
 assert(end-begin<1000000000ULL);
 printf("CASE concurrent_snapshot_and_200_queries expected=200_under_1s actual=200 elapsed_ns=%llu PASS\n",(unsigned long long)(end-begin));
 printf("TELEMETRY_STATE accepted=%llu rejected=%llu latest_seq=%u queries=%u\n",(unsigned long long)r.accepted,(unsigned long long)r.rejected,r.latest_sensor.seq,seq);
 assert(!name_close(co));return 0;
}
