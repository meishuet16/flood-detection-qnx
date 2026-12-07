#include "flood_msg.h"
#include "crc32.h"
#include "rt_util.h"
#include <assert.h>
#include "../test_assert.h"
#include <errno.h>
#include <stdio.h>
#include <pthread.h>
#include <string.h>
#include <sys/dispatch.h>
#include <time.h>
#include <unistd.h>
typedef struct {int channel,pulse_coid,server;struct sigevent event;} subscriber_t;
static void pause_ms(long ms){struct timespec t={ms/1000,(ms%1000)*1000000};while(nanosleep(&t,&t)==-1)assert(errno==EINTR);}
static void subscribe(subscriber_t *s,uint32_t seq,int expected) {
 if(s->server<0){s->channel=ChannelCreate(0);assert(s->channel>=0);s->pulse_coid=ConnectAttach(0,0,s->channel,_NTO_SIDE_CHANNEL,0);assert(s->pulse_coid>=0);s->server=name_open(BROKER_NAME,0);assert(s->server>=0);
 struct _server_info server_info;assert(ConnectServerInfo(0,s->server,&server_info)>=0);
 int independent=ConnectAttach(server_info.nd,server_info.pid,server_info.chid,_NTO_SIDE_CHANNEL,_NTO_COF_NOSHARE);assert(independent>=0);assert(!ConnectDetach(s->server));s->server=independent;
 SIGEV_PULSE_INIT(&s->event,s->pulse_coid,10,PULSE_ANOMALY,0);SIGEV_MAKE_UPDATEABLE(&s->event);assert(!MsgRegisterEvent(&s->event,s->server));}
 flood_subscribe_msg_t m={0};m.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_SUBSCRIBE,.src_id=SRC_TELEMETRY,.seq=seq,.token=0x735433,.len=sizeof(m.event)};m.event=s->event;
 assert(!rt_now_ns(&m.h.ts_ns));assert(!flood_message_crc(&m.h,&m.event,sizeof(m.event),&m.h.crc));flood_reply_t r={0};
 int rc=MsgSend(s->server,&m,sizeof(m),&r,sizeof(r));int actual=rc==-1 ? errno:r.status;
 printf("CASE subscribe_seq_%u expected=%d actual=%d %s\n",seq,expected,actual,actual==expected ? "PASS":"FAIL");assert(actual==expected);
}
static void close_sub(subscriber_t *s) {assert(!MsgUnregisterEvent(&s->event));assert(!ConnectDetach(s->server));assert(!ConnectDetach(s->pulse_coid));assert(!ChannelDestroy(s->channel));s->server=-1;}
static void record(int co,uint32_t seq,int level,int risk,int bad) {
 flood_sensor_msg_t m={0};m.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_SENSOR,.src_id=SRC_SENSOR,.seq=seq,.token=0x735431,.len=sizeof(m.rec)};
 assert(!rt_now_ns(&m.h.ts_ns));m.rec=(sensor_rec_t){.sample_ts_ns=m.h.ts_ns,.seq=seq,.level_mm=level,.risk=(uint8_t)risk};
 if(bad)m.h.token=0;
 assert(!flood_message_crc(&m.h,&m.rec,sizeof(m.rec),&m.h.crc));flood_reply_t r;
 assert(!MsgSend(co,&m,sizeof(m),&r,sizeof(r)));assert(r.status==(bad ? E_TOKEN:0));
}
typedef struct {int co;uint32_t seq;int status;} race_t;
static void *send_race(void *arg) {
 race_t *a=arg;flood_sensor_msg_t m={0};m.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_SENSOR,.src_id=SRC_SENSOR,.seq=a->seq,.token=0x735431,.len=sizeof(m.rec)};
 assert(!rt_now_ns(&m.h.ts_ns));m.rec=(sensor_rec_t){.sample_ts_ns=m.h.ts_ns,.seq=a->seq,.level_mm=4005,.risk=3};assert(!flood_message_crc(&m.h,&m.rec,sizeof(m.rec),&m.h.crc));flood_reply_t r={0};int rc=MsgSend(a->co,&m,sizeof(m),&r,sizeof(r));assert(!rc);a->status=r.status;return NULL;
}
static void unauthorized_subscribe(subscriber_t *s) {
 flood_subscribe_msg_t m={0};m.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_SUBSCRIBE,.src_id=SRC_ACTUATOR,.seq=1,.token=0x735432,.len=sizeof(m.event)};m.event=s->event;
 assert(!rt_now_ns(&m.h.ts_ns));assert(!flood_message_crc(&m.h,&m.event,sizeof(m.event),&m.h.crc));flood_reply_t r={0};
 int rc=MsgSend(s->server,&m,sizeof(m),&r,sizeof(r));assert(!rc);printf("CASE unauthorized_subscription expected=%d actual=%d %s\n",E_POLICY,r.status,r.status==E_POLICY?"PASS":"FAIL");assert(r.status==E_POLICY);
}
static void pulse(subscriber_t *s,int expected,int value){uint64_t ns=expected ? 1000000000ULL:50000000ULL;assert(!TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_RECEIVE,NULL,&ns,NULL));struct _pulse p;int rc=MsgReceivePulse(s->channel,&p,sizeof(p),NULL);
 if(expected){assert(!rc && p.code==PULSE_ANOMALY && p.value.sival_int==value);}else assert(rc==-1 && errno==ETIMEDOUT);
 printf("CASE notification expected=%d value=%d actual=%s PASS\n",expected,value,expected ? "pulse":"no_pulse");}
int main(int argc,char **argv){setvbuf(stdout,NULL,_IONBF,0);assert(!rt_set_sched(SCHED_FIFO,10));subscriber_t s[9];memset(s,0,sizeof(s));for(int i=0;i<9;++i)s[i].server=-1;
 subscribe(&s[0],1,0);
 if(argc>1 && !strcmp(argv[1],"hold")){puts("SUBSCRIBER_READY");fflush(stdout);for(int i=0;i<300;++i)pause_ms(100);return 0;}
 int sensor=name_open(BROKER_NAME,0);assert(sensor>=0);
 unauthorized_subscribe(&s[0]);
 assert(!MsgSendPulse(sensor,10,PULSE_ANOMALY,2345));assert(!MsgSendPulse(sensor,10,PULSE_ANOMALY,2345));pulse(&s[0],0,0);
 record(sensor,1,2345,3,1);pulse(&s[0],0,0);
 record(sensor,1,2345,3,0);pulse(&s[0],1,2345); /* first accepted record is elevated */
 record(sensor,2,2346,3,0);pulse(&s[0],0,0); /* duplicate hints cannot cause repeat */
 record(sensor,3,2347,1,0);pulse(&s[0],0,0); /* decrease */
 record(sensor,4,3000,3,0);pulse(&s[0],1,3000); /* escalation without hint */
 record(sensor,5,3001,4,0);pulse(&s[0],1,3001); /* enter DEGRADED */
 record(sensor,6,3002,4,0);pulse(&s[0],0,0); /* remain DEGRADED */
 record(sensor,7,3003,3,0);pulse(&s[0],1,3003); /* recover into CRITICAL */
 record(sensor,8,3004,0,0);pulse(&s[0],0,0); /* recover to NORMAL */
 subscribe(&s[0],2,0);record(sensor,9,4000,1,0);pulse(&s[0],1,4000); /* replacement receives later transition */
 race_t a={name_open(BROKER_NAME,0),10,99},b={name_open(BROKER_NAME,0),10,99};assert(a.co>=0&&b.co>=0);pthread_t ta,tb;assert(!pthread_create(&ta,NULL,send_race,&a));assert(!pthread_create(&tb,NULL,send_race,&b));assert(!pthread_join(ta,NULL));assert(!pthread_join(tb,NULL));
 assert((a.status==0&&b.status==E_REPLAY)||(b.status==0&&a.status==E_REPLAY));printf("CASE concurrent_duplicate expected=one_accept_one_replay actual=%d,%d PASS\n",a.status,b.status);pulse(&s[0],1,4005);assert(!name_close(a.co));assert(!name_close(b.co));
 for(int i=1;i<8;++i)subscribe(&s[i],(uint32_t)i+2,0);
 subscribe(&s[8],10,ENOSPC);close_sub(&s[1]);pause_ms(100);subscribe(&s[8],10,0);
 for(int i=0;i<9;++i)if(s[i].server>=0)close_sub(&s[i]);
 assert(!name_close(sensor));puts("PASS registered post-reply event, mm value, untrusted pulse isolation, escalation, replacement, 8-slot bound, disconnect capacity reuse");return 0;
}
