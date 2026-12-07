/* Registered-event context outlives the subscription reply while its client
 * thread/connection live (QNX 8 MsgRegisterEvent example). Never reply twice. */
#include "events.h"
#include "flood_cfg.h"
#include "rt_util.h"
#include "tlog.h"
#include <pthread.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#define SUBSCRIPTIONS 8
#define HINTS 8
typedef struct {int used,closing,scoid,pending,level,inflight;uint64_t generation;rcvid_t rcvid;struct sigevent event;} subscription_t;
typedef struct {int used,scoid,level;uint64_t at;} hint_t;
static subscription_t subs[SUBSCRIPTIONS];static hint_t hints[HINTS];
static pthread_mutex_t mutex;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static pthread_t thread;static int stopping;static unsigned hint_next;static uint64_t generation;
static int have_risk;static uint8_t last_severity;static int was_degraded;
static void checked(int e) {if(e)abort();}
static void *deliver(void *unused) {
 (void)unused;int e=rt_set_sched(SCHED_FIFO,10);if(!e)e=rt_print_self("broker-event-delivery",SCHED_FIFO,10);if(e)return (void *)(intptr_t)e;
 checked(pthread_mutex_lock(&mutex));
 for(;;) {
  int slot=-1;for(int i=0;i<SUBSCRIPTIONS;++i)if(subs[i].used && !subs[i].closing && subs[i].pending){slot=i;break;}
  if(slot<0){if(stopping)break;checked(pthread_cond_wait(&changed,&mutex));continue;}
  subscription_t job=subs[slot];subs[slot].pending=0;++subs[slot].inflight;
  checked(pthread_mutex_unlock(&mutex));
  job.event.sigev_value.sival_int=job.level;
  int result=MsgDeliverEvent(job.rcvid,&job.event);int error=result==-1 ? errno:0;
  (void)tlog_emit("events",result==-1 ? "EVENT_FAIL":"EVENT_SENT",0,job.scoid,error,"registered anomaly value=water_mm");
  checked(pthread_mutex_lock(&mutex));--subs[slot].inflight;
  /* A revoked/replaced handle cannot delete a newer subscription. */
  if((error==ESRCH || error==EBADF || error==EINVAL) && subs[slot].generation==job.generation)subs[slot].used=0;
  checked(pthread_cond_broadcast(&changed));
 }
 checked(pthread_mutex_unlock(&mutex));return NULL;
}
int broker_events_init(void) {
 pthread_mutexattr_t attr;int error=pthread_mutexattr_init(&attr);if(error)return error;
 error=pthread_mutexattr_setprotocol(&attr,PTHREAD_PRIO_INHERIT);
 if(!error)error=pthread_mutex_init(&mutex,&attr);
 int clean=pthread_mutexattr_destroy(&attr);if(error || clean)return error ? error:clean;
 memset(subs,0,sizeof(subs));memset(hints,0,sizeof(hints));stopping=0;have_risk=0;last_severity=0;was_degraded=0;
 error=pthread_create(&thread,NULL,deliver,NULL);
 if(error) {int destroy=pthread_mutex_destroy(&mutex);return destroy ? destroy:error;}
 return 0;
}
int broker_events_shutdown(void) {
 checked(pthread_mutex_lock(&mutex));stopping=1;checked(pthread_cond_broadcast(&changed));checked(pthread_mutex_unlock(&mutex));
 void *result=NULL;int e=pthread_join(thread,&result);int clean=pthread_mutex_destroy(&mutex);return e ? e:result ? (int)(intptr_t)result:clean;
}
void broker_events_hint(int scoid,int level,uint64_t now) {
 checked(pthread_mutex_lock(&mutex));
 unsigned slot=HINTS;for(unsigned i=0;i<HINTS;++i)if(hints[i].used && hints[i].scoid==scoid){slot=i;break;}
 if(slot==HINTS)slot=hint_next++%HINTS;
 hints[slot]=(hint_t){1,scoid,level,now};checked(pthread_mutex_unlock(&mutex));
}
int broker_events_accept(const flood_hdr_t *h,const sensor_rec_t *r,void *context) {
 broker_event_context_t *c=context;if(!c)return h->kind==MSG_SUBSCRIBE ? ENOTSUP:0;
 checked(pthread_mutex_lock(&mutex));
 if(h->kind==MSG_SUBSCRIBE) {
  int slot=-1;
  for(int i=0;i<SUBSCRIPTIONS;++i)if(subs[i].used && subs[i].scoid==c->scoid){slot=i;break;}
  if(slot<0)for(int i=0;i<SUBSCRIPTIONS;++i)if(!subs[i].used && !subs[i].inflight && !subs[i].closing){slot=i;break;}
  if(slot<0 || subs[slot].closing){checked(pthread_mutex_unlock(&mutex));return ENOSPC;}
  /* Opaque registered handle: let the kernel enforce identity and rights. */
  subscription_t *s=&subs[slot];s->used=1;s->scoid=c->scoid;s->rcvid=c->rcvid;
  memcpy(&s->event,c->event,sizeof(s->event));s->generation=++generation;s->pending=0;
 } else if(h->kind==MSG_SENSOR && r) {
  /* The accepted, validated record alone defines transitions. NORMAL..CRITICAL
   * are ordered 0..3; DEGRADED is separate health state (wire value 4). */
  int notify=0;uint8_t severity=r->risk<=3 ? r->risk:0;int degraded=r->risk==4;
  if(!have_risk) notify=degraded || severity>0;
  else if(degraded && !was_degraded) notify=1; /* enter DEGRADED once */
  else if(!degraded && was_degraded) notify=severity>0; /* recovery into elevated risk */
  else if(!degraded && !was_degraded && severity>last_severity) notify=1;
  have_risk=1;last_severity=severity;was_degraded=degraded;
  /* Hints are bounded diagnostics only. Expiry/consumption never decides
   * authentication or event delivery; equal levels do not identify samples. */
  for(int i=0;i<HINTS;++i)if(hints[i].used &&
     (c->now<hints[i].at || c->now-hints[i].at>STALE_NS || hints[i].scoid==c->scoid))hints[i].used=0;
  if(notify)for(int i=0;i<SUBSCRIPTIONS;++i)if(subs[i].used && !subs[i].closing){subs[i].pending=1;subs[i].level=r->level_mm;}
  if(notify)checked(pthread_cond_signal(&changed));
 }
 checked(pthread_mutex_unlock(&mutex));return 0;
}
int broker_events_disconnect(int scoid) {
 checked(pthread_mutex_lock(&mutex));int slot=-1;
 for(int i=0;i<SUBSCRIPTIONS;++i)if((subs[i].used || subs[i].closing) && subs[i].scoid==scoid){
  if(subs[i].closing){checked(pthread_mutex_unlock(&mutex));return EALREADY;}
  slot=i;subs[i].closing=1;break;
 }
 for(int i=0;i<HINTS;++i)if(hints[i].used && hints[i].scoid==scoid)hints[i].used=0;
 while(slot>=0 && subs[slot].inflight)checked(pthread_cond_wait(&changed,&mutex));
 checked(pthread_mutex_unlock(&mutex));
 int result=ConnectDetach(scoid);int error=result==-1 ? errno:0;
 checked(pthread_mutex_lock(&mutex));if(slot>=0)memset(&subs[slot],0,sizeof(subs[slot]));checked(pthread_mutex_unlock(&mutex));
 return error;
}
