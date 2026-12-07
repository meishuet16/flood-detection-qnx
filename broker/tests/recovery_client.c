#include "test_protocol.h"
#include "rt_util.h"
#include <assert.h>
#include "../test_assert.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <time.h>
#include <unistd.h>
static void pause_ms(long ms){struct timespec t={ms/1000,ms%1000*1000000};while(nanosleep(&t,&t)==-1)assert(errno==EINTR);}
static int connect_server(void){for(int i=0;i<50;++i){int co=name_open(BROKER_NAME,0);if(co>=0)return co;pause_ms(100);}return -1;}
static int request(int co,unsigned delay,unsigned nonce,uint64_t timeout){p3_test_request_t q={P3_TEST_TYPE,1,nonce,delay};p3_test_reply_t r={0};assert(!TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_SEND|_NTO_TIMEOUT_REPLY,NULL,&timeout,NULL));int rc=MsgSend(co,&q,sizeof(q),&r,sizeof(r));if(rc==-1)return errno;assert(r.nonce==nonce);return 0;}
int main(int argc,char **argv){setvbuf(stdout,NULL,_IONBF,0);assert(!rt_set_sched(SCHED_FIFO,15));int co=connect_server();assert(co>=0);
 if(argc>1 && !strcmp(argv[1],"reconnect")){
  puts("RECONNECT_READY");int observed=0,opens=1,ok=0;
  for(int i=0;i<40;++i){int e=request(co,0,(unsigned)i,100000000);if(!e)++ok;else {observed=1;assert(!name_close(co));co=connect_server();assert(co>=0);++opens;}pause_ms(100);}
  assert(observed && opens>=2 && ok>10);printf("CASE broker_restart expected=reconnect actual=opens_%d successful_%d PASS\n",opens,ok);
 }else if(argc>1 && !strcmp(argv[1],"pending")){
  puts("PENDING_READY");for(int i=0;i<100;++i){int e=request(co,100,(unsigned)i,1000000000);if(e){printf("PENDING_END errno=%d\n",e);break;}}
 }else{
  int e=request(co,100,1,10000000);printf("CASE send_timeout expected=%d actual=%d %s\n",ETIMEDOUT,e,e==ETIMEDOUT ? "PASS":"FAIL");assert(e==ETIMEDOUT);
  for(unsigned i=2;i<102;++i)assert(!request(co,0,i,100000000));
  puts("PASS timeout released and 100 subsequent requests received exactly one matching reply");
 }
 assert(!name_close(co));return 0;}
