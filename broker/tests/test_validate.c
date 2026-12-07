#include "validate.h"
#include "crc32.h"
#include "p1_uplink_adapter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/neutrino.h>
#include <unistd.h>
static int check(const void *data,size_t capacity,ssize_t copied,ssize_t sent) {
 flood_hdr_t out={0};return broker_validate_structure(data,capacity,copied,sent,&out);
}
static int connection;
static void *ipc_sender(void *unused) {
 (void)unused;
 sensor_rec_t rec={0};rec.seq=1;rec.sample_ts_ns=100;rec.level_mm=2000;
 for(unsigned i=0;i<6;++i) {
  unsigned char data[300]={0};flood_sensor_msg_t msg;
  assert(p1_uplink_build_message(&rec,0,200,&msg)==0);
  size_t len=sizeof(msg);int expected=0;
  if(i==1) {len=31;expected=E_LEN;}
  if(i==2) {len=300;expected=E_LEN;}
  if(i==3) {len=300;msg.h.version=2;expected=E_VERSION;}
  if(i==4) {msg.rec.level_mm^=1;expected=E_CRC;}
  if(i==5) {msg.h.len=UINT32_MAX;expected=E_LEN;}
  memcpy(data,&msg,sizeof(msg));int reply=999;
  uint64_t timeout=2000000000ULL;
  assert(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL)==0);
  assert(MsgSend(connection,data,len,&reply,sizeof(reply))==0 && reply==expected);
 }
 return NULL;
}
static void real_ipc_lengths(void) {
 int channel=ChannelCreate(0);assert(channel>=0);
 connection=ConnectAttach(0,getpid(),channel,_NTO_SIDE_CHANNEL,0);assert(connection>=0);
 pthread_t sender;assert(pthread_create(&sender,NULL,ipc_sender,NULL)==0);
 for(unsigned i=0;i<6;++i) {
  unsigned char buffer[64];struct _msg_info info;flood_hdr_t hdr;
  uint64_t timeout=2000000000ULL;
  assert(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_RECEIVE,NULL,&timeout,NULL)==0);
  rcvid_t rc=MsgReceive(channel,buffer,sizeof(buffer),&info);assert(rc>0);
  int status=broker_validate_structure(buffer,sizeof(buffer),info.msglen,info.srcmsglen,&hdr);
  printf("STRUCTURE_IPC copied=%lld source=%lld status=%d\n",(long long)info.msglen,(long long)info.srcmsglen,status);
  assert(MsgReply(rc,0,&status,sizeof(status))==0);
 }
 assert(pthread_join(sender,NULL)==0);assert(ConnectDetach(connection)==0);assert(ChannelDestroy(channel)==0);
}
int main(void) {
 sensor_rec_t rec={0};rec.seq=10;rec.sample_ts_ns=100;rec.level_mm=1000;
 flood_sensor_msg_t m;assert(p1_uplink_build_message(&rec,0,200,&m)==0);
 assert(check(&m,sizeof(m),sizeof(m),sizeof(m))==0);
 /* Probe every short header and payload without reading outside capacity. */
 for(size_t n=0;n<sizeof(flood_hdr_t);++n) assert(check(&m,n,(ssize_t)n,(ssize_t)n)==E_LEN);
 for(size_t n=sizeof(flood_hdr_t);n<sizeof(m);++n) assert(check(&m,n,(ssize_t)n,sizeof(m))==E_LEN);
 assert(check(NULL,64,64,64)==E_LEN);
 assert(check(&m,64,-1,64)==E_LEN && check(&m,64,64,-1)==E_LEN);
 m.h.version=2;m.h.len=UINT32_MAX;m.h.crc=0;
 assert(check(&m,64,64,64)==E_VERSION);
 m.h.version=FLOOD_VERSION;m.h.type=0;
 assert(check(&m,64,64,64)==E_VERSION);
 m.h.type=FLOOD_MSG_TYPE;
 assert(check(&m,64,64,64)==E_LEN);
 m.h.len=sizeof(rec);
 assert(check(&m,64,64,64)==E_CRC);
 assert(p1_uplink_build_message(&rec,0,200,&m)==0);
 m.rec.level_mm^=1;assert(check(&m,64,64,64)==E_CRC);
 m.rec.level_mm^=1;
 assert(check(&m,64,65,65)==E_LEN);
 assert(check(&m,64,64,300)==E_LEN);
 m.h.len=0;assert(check(&m,64,32,32)==E_LEN);
 real_ipc_lengths();
 puts("PASS structural stages 1-4, P1 CRC, header/payload truncation, overflow and validation precedence");return 0;
}
