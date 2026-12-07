#include "rt_util.h"
#include "flood_cfg.h"
#include <assert.h>
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <sys/neutrino.h>
#include <unistd.h>
int main(void) {
 uint64_t a,b; int policy,priority;
 assert(rt_now_ns(&a)==0 && rt_now_ns(&b)==0 && b>=a);
 assert(rt_now_ns(NULL)==-EINVAL && rt_pin_cpu(0)==-EINVAL);
 assert(rt_pin_cpu(CPU_RUNMASK)==0 && rt_set_sched(SCHED_FIFO,30)==0);
 assert(rt_get_sched(&policy,&priority)==0 && policy==SCHED_FIFO && priority==30);
 assert(rt_print_self("rt-test",SCHED_FIFO,30)==0);
 assert(rt_print_self("expected-mismatch",SCHED_FIFO,29)==-EPROTO);
 int ch=ChannelCreate(0); assert(ch>=0);
 int co=ConnectAttach(0,getpid(),ch,_NTO_SIDE_CHANNEL,0); assert(co>=0);
 timer_t t; assert(rt_periodic_pulse(&t,co,30,PULSE_TIMER,10000000ULL)==0);
 for(int i=0;i<3;++i) {
  struct _pulse p; uint64_t timeout=1000000000ULL;
  assert(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_RECEIVE,NULL,&timeout,NULL)==0);
  assert(MsgReceivePulse(ch,&p,sizeof(p),NULL)==0 && p.code==PULSE_TIMER);
 }
 assert(rt_timer_delete(t)==0); assert(ConnectDetach(co)==0); assert(ChannelDestroy(ch)==0);
 puts("PASS real-time clock, scheduling, mismatch, affinity and timer pulses"); return 0;
}
