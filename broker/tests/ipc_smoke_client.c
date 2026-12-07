#include "test_protocol.h"
#include "rt_util.h"
#include <assert.h>
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <unistd.h>
static int send_bounded(int co,const void *msg,size_t size,void *reply,size_t reply_size) {
 uint64_t timeout=2000000000ULL;
 if(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL)==-1) return -1;
 return MsgSend(co,msg,size,reply,reply_size);
}
int main(int argc,char **argv) {
 int priority=argc>1 ? atoi(argv[1]):15;
 assert(priority==15 || priority==10);
 assert(rt_set_sched(SCHED_FIFO,priority)==0);
 int co=name_open(BROKER_NAME,0);if(co==-1) {perror("name_open");return 1;}
 p3_test_request_t request={P3_TEST_TYPE,P3_TEST_VERSION,12345,0};p3_test_reply_t reply;
 if(argc>2 && !strcmp(argv[2],"disabled")) {
  assert(send_bounded(co,&request,sizeof(request),&reply,sizeof(reply))==-1 && errno==ENOSYS);
  assert(name_close(co)==0);puts("PASS default test handshake disabled");return 0;
 }
 if(argc>2 && !strcmp(argv[2],"stress")) {
  for(unsigned i=0;i<50;++i) {
   request.nonce=(unsigned)getpid()*100+i;request.delay_ms=10;
   assert(send_bounded(co,&request,sizeof(request),&reply,sizeof(reply))==0);
   assert(reply.nonce==request.nonce && reply.status==0 && reply.worker>=0 && reply.worker<2);
  }
  assert(name_close(co)==0);puts("PASS 50 concurrent handshake replies with unique nonces");return 0;
 }
 assert(send_bounded(co,&request,sizeof(request),&reply,sizeof(reply))==0);
 assert(reply.nonce==request.nonce && reply.status==0);
 assert(reply.policy==SCHED_FIFO && reply.priority==priority);
 printf("HANDSHAKE worker=%d policy=%d actual_priority=%d client_priority=%d\n",reply.worker,reply.policy,reply.priority,priority);
 uint16_t connect=_IO_CONNECT;
 assert(send_bounded(co,&connect,sizeof(connect),NULL,0)==0);
 flood_reply_t short_reply;
 assert(send_bounded(co,&request,0,&short_reply,sizeof(short_reply))==0 && short_reply.status==E_LEN);
 assert(send_bounded(co,&request,sizeof(request)-1,&reply,sizeof(reply))==-1 && errno==EBADMSG);
 request.version=2;
 assert(send_bounded(co,&request,sizeof(request),&reply,sizeof(reply))==-1 && errno==EINVAL);
 request.version=P3_TEST_VERSION;request.delay_ms=101;
 assert(send_bounded(co,&request,sizeof(request),&reply,sizeof(reply))==-1 && errno==EINVAL);
 request.delay_ms=0;
 assert(send_bounded(co,&request,sizeof(request),&reply,1)==-1 && errno==EMSGSIZE);
 unsigned char short_msg=0;
 assert(send_bounded(co,&short_msg,1,&short_reply,sizeof(short_reply))==0 && short_reply.status==E_LEN);
 unsigned char oversized[300]={0};memcpy(oversized,&request,sizeof(request));
 assert(send_bounded(co,oversized,sizeof(oversized),&reply,sizeof(reply))==-1 && errno==EMSGSIZE);
 uint16_t unknown=_IO_READ;
 assert(send_bounded(co,&unknown,sizeof(unknown),&reply,sizeof(reply))==-1 && errno==ENOSYS);
 flood_sensor_msg_t sensor={0};sensor.h.type=FLOOD_MSG_TYPE;
 flood_reply_t rejected;
 assert(send_bounded(co,&sensor,sizeof(sensor),&rejected,sizeof(rejected))==0 && rejected.status==E_VERSION);
 assert(MsgSendPulse(co,priority,PULSE_ANOMALY,2600)==0);
 assert(name_close(co)==0);
 puts("PASS native IPC handshake, short/oversized/unknown errors, unversioned sensor rejection and pulse");return 0;
}
