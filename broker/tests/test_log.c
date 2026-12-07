#include "tlog.h"
#include "rt_util.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <sys/stat.h>
#include <inttypes.h>
static void *producer(void *arg) {
 unsigned base=(unsigned)(uintptr_t)arg;
 for(unsigned i=0;i<2000;++i) {int e=tlog_emit("producer","MSG_OK",base+i,1,2,"comma, quote\" newline\nend");assert(e==0 || e==-ENOBUFS);}
 return NULL;
}
int main(void) {
 assert(rt_set_sched(SCHED_FIFO,30)==0);
 assert(mkdir("/tmp/p3-common-log",0700)==0 || errno==EEXIST);
 assert(tlog_init("/tmp/p3-common-log","common-test")==0);
 assert(tlog_init("/tmp/p3-common-log","other")==-EALREADY);
 pthread_t p[4];
 for(unsigned i=0;i<4;++i) assert(pthread_create(&p[i],NULL,producer,(void *)(uintptr_t)(i*2000))==0);
 for(unsigned i=0;i<4;++i) assert(pthread_join(p[i],NULL)==0);
 assert(tlog_shutdown()==0);
 tlog_stats_t s;assert(tlog_stats(&s)==0);
 assert(s.accepted+s.dropped==8000 && s.written==s.accepted && s.dropped>0 && s.high_water<=TLOG_CAPACITY);
 assert(tlog_emit("late","MSG_OK",0,0,0,"")==-ESHUTDOWN);
 printf("PASS logger accepted=%" PRIu64 " written=%" PRIu64 " dropped=%" PRIu64 " high_water=%u trace_errors=%" PRIu64 "\n",s.accepted,s.written,s.dropped,s.high_water,s.trace_errors);
 assert(tlog_init("/tmp/p3-common-log","restart")==0);
 assert(tlog_emit("final","OUTPUT",123,3,4,"final flush")==0);
 assert(tlog_shutdown()==0);assert(tlog_stats(&s)==0 && s.written==1);
 puts("PASS logger restart and final flush");return 0;
}
