#ifndef FLOOD_RT_UTIL_H
#define FLOOD_RT_UTIL_H
#include <stdint.h>
#include <time.h>
/* Utilities return 0 on success or negative errno. Current thread only. */
int rt_now_ns(uint64_t *ns);
int rt_set_sched(int policy,int priority);
int rt_get_sched(int *policy,int *priority);
int rt_pin_cpu(unsigned mask);
int rt_print_self(const char *role,int expected_policy,int expected_priority);
/* Caller owns coid/channel and must delete timer before detaching coid. */
int rt_periodic_pulse(timer_t *timer,int coid,int priority,int code,uint64_t period_ns);
int rt_timer_delete(timer_t timer);
#endif
