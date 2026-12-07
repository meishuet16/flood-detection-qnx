#include "rt_util.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
int rt_now_ns(uint64_t *ns) {
 struct timespec t; if(!ns) return -EINVAL;
 if(clock_gettime(CLOCK_MONOTONIC,&t)==-1) return -errno;
 *ns=(uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec; return 0;
}
int rt_get_sched(int *policy,int *priority) {
 struct sched_param p; if(!policy || !priority) return -EINVAL;
 int e=pthread_getschedparam(pthread_self(),policy,&p);
 if(e) return -e;
 *priority=p.sched_priority; return 0;
}
int rt_set_sched(int policy,int priority) {
 struct sched_param p; memset(&p,0,sizeof(p)); p.sched_priority=priority;
 if(policy!=SCHED_FIFO && policy!=SCHED_RR) return -EINVAL;
 int e=pthread_setschedparam(pthread_self(),policy,&p); return -e;
}
int rt_pin_cpu(unsigned mask) {
 if(!mask) return -EINVAL;
 return ThreadCtl(_NTO_TCTL_RUNMASK,(void *)(uintptr_t)mask)==-1 ? -errno:0;
}
int rt_print_self(const char *role,int expected_policy,int expected_priority) {
 int policy,priority; if(!role) return -EINVAL;
 int e=rt_get_sched(&policy,&priority); if(e) return e;
 if(fprintf(stderr,"THREAD_START role=%s policy=%d priority=%d expected=%d\n",role,policy,priority,expected_priority)<0) return -EIO;
 return policy==expected_policy && priority==expected_priority ? 0:-EPROTO;
}
int rt_periodic_pulse(timer_t *timer,int coid,int priority,int code,uint64_t period) {
 struct sigevent ev; struct itimerspec it; timer_t t;
 if(!timer || coid<0 || !period || priority<1 || code<_PULSE_CODE_MINAVAIL || code>_PULSE_CODE_MAXAVAIL) return -EINVAL;
 memset(&ev,0,sizeof(ev)); memset(&it,0,sizeof(it));
 SIGEV_PULSE_INIT(&ev,coid,priority,code,0);
 if(timer_create(CLOCK_MONOTONIC,&ev,&t)==-1) return -errno;
 it.it_value.tv_sec=(time_t)(period/1000000000ULL);
 it.it_value.tv_nsec=(long)(period%1000000000ULL); it.it_interval=it.it_value;
 if(timer_settime(t,0,&it,NULL)==-1) {int e=errno; (void)timer_delete(t); return -e;}
 *timer=t; return 0;
}
int rt_timer_delete(timer_t timer) {return timer_delete(timer)==-1 ? -errno:0;}
