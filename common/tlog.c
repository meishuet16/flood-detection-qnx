#include "tlog.h"
#include "rt_util.h"
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/trace.h>

/* Fixed event spellings shared by all module CSVs. Extra module-specific events
 * are allowed; event ids here keep required events stable in kernel traces. */
static const char *const events[]={"SAMPLE","FUSE","STATE","ACT_WAKE","OUTPUT",
 "LOCK_REQ","LOCK_GOT","LOCK_REL","MSG_RX","MSG_OK","MSG_REJ","PULSE",
 "DISCONNECT","HB_MISS","DEADLINE_MISS","RACE_DETECTED"};
typedef struct {uint64_t ts;uint32_t seq;int64_t v1,v2;char thread[32],event[32],note[160];} row_t;
static row_t queue[TLOG_CAPACITY];
static unsigned head,count;
static int active,stopping;
static FILE *file;
static char module_name[32];
static pthread_t writer;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;
/* These static primitives have process lifetime. A pthread failure indicates a
 * broken synchronization invariant; fail immediately rather than race onward. */
static void checked(int error) { if(error) abort(); }
static void queue_lock(void) { checked(pthread_mutex_lock(&lock)); }
static void queue_unlock(void) { checked(pthread_mutex_unlock(&lock)); }
static tlog_stats_t stats;
static _Atomic uint64_t trace_errors;
static int csv_string(FILE *f,const char *s) {
 if(fputc('"',f)==EOF) return -EIO;
 for(;*s;++s) {if(*s=='"' && fputc('"',f)==EOF) return -EIO; if(fputc(*s,f)==EOF) return -EIO;}
 return fputc('"',f)==EOF ? -EIO:0;
}
static int write_row(const row_t *r) {
 if(fprintf(file,"%" PRIu64 ",",r->ts)<0 || csv_string(file,module_name) || fputc(',',file)==EOF ||
 csv_string(file,r->thread) || fputc(',',file)==EOF || csv_string(file,r->event) ||
 fprintf(file,",%" PRIu32 ",%" PRId64 ",%" PRId64 ",",r->seq,r->v1,r->v2)<0 ||
 csv_string(file,r->note) || fputc('\n',file)==EOF) return -EIO;
 return 0;
}
static void *write_loop(void *unused) {
 (void)unused;
 int start=rt_print_self("tlog-writer",SCHED_FIFO,1);
 if(start) {queue_lock();stats.io_error=start;queue_unlock();}
 for(;;) {
  row_t batch[32]; unsigned n=0;
  queue_lock();
  while(!count && !stopping) checked(pthread_cond_wait(&ready,&lock));
  while(count && n<32) {batch[n++]=queue[head];head=(head+1)%TLOG_CAPACITY;--count;}
  int done=stopping && !count;
  queue_unlock();
  uint64_t written=0; int error=0;
  for(unsigned i=0;i<n;++i) {if(write_row(&batch[i])) error=-EIO; else ++written;}
  if(n && fflush(file)==EOF) error=-EIO;
  queue_lock();stats.written+=written;if(error) stats.io_error=error;queue_unlock();
  if(done) break;
 }
 return NULL;
}
int tlog_init(const char *directory,const char *module) {
 if(!directory || !module || !*module || strlen(module)>=sizeof(module_name) || strchr(module,'/') || strchr(module,'\\')) return -EINVAL;
 queue_lock();int busy=active;queue_unlock();if(busy) return -EALREADY;
 char path[512]; int n=snprintf(path,sizeof(path),"%s/%s.csv",directory,module);
 if(n<0 || (size_t)n>=sizeof(path)) return -ENAMETOOLONG;
 FILE *f=fopen(path,"w"); if(!f) return -errno;
 if(fputs("ts_ns,module,thread,event,seq,value1,value2,note\n",f)==EOF) {fclose(f);return -EIO;}
 pthread_attr_t attr;int e=pthread_attr_init(&attr);
 if(e) {fclose(f);return -e;}
 struct sched_param sp={0};sp.sched_priority=1;
 if(!(e=pthread_attr_setinheritsched(&attr,PTHREAD_EXPLICIT_SCHED))) e=pthread_attr_setschedpolicy(&attr,SCHED_FIFO);
 if(!e) e=pthread_attr_setschedparam(&attr,&sp);
 queue_lock();
 head=count=0;stopping=0;memset(&stats,0,sizeof(stats));atomic_store(&trace_errors,0);
 strcpy(module_name,module);file=f;
 if(!e) e=pthread_create(&writer,&attr,write_loop,NULL);
 if(!e) active=1;
 queue_unlock();checked(pthread_attr_destroy(&attr));
 if(e) {fclose(f);return -e;}return 0;
}
int tlog_emit_at(const char *thread,const char *event,uint64_t ts,uint32_t seq,int64_t v1,int64_t v2,const char *note) {
 if(!thread || !event || !note) return -EINVAL;
 row_t row={0};
 if(strlen(thread)>=sizeof(row.thread)||strlen(event)>=sizeof(row.event)||strlen(note)>=sizeof(row.note)) return -EMSGSIZE;
 row.ts=ts;row.seq=seq;row.v1=v1;row.v2=v2;
 strcpy(row.thread,thread);strcpy(row.event,event);strcpy(row.note,note);
 queue_lock();
 if(!active || stopping) {queue_unlock();return -ESHUTDOWN;}
 if(count==TLOG_CAPACITY) {++stats.dropped;queue_unlock();return -ENOBUFS;}
 queue[(head+count)%TLOG_CAPACITY]=row;++count;++stats.accepted;
 if(count>stats.high_water) stats.high_water=count;
 checked(pthread_cond_signal(&ready));queue_unlock();
 unsigned id=16;
 for(unsigned i=0;i<sizeof(events)/sizeof(events[0]);++i) if(!strcmp(event,events[i])) {id=i;break;}
 if(TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT,100+id,event)==-1) atomic_fetch_add(&trace_errors,1);
 return 0;
}
int tlog_emit(const char *thread,const char *event,uint32_t seq,int64_t v1,int64_t v2,const char *note) {
 uint64_t now;int e=rt_now_ns(&now);return e ? e:tlog_emit_at(thread,event,now,seq,v1,v2,note);
}
int tlog_stats(tlog_stats_t *out) {
 if(!out) return -EINVAL;
 queue_lock();*out=stats;queue_unlock();
 out->trace_errors=atomic_load(&trace_errors);return 0;
}
int tlog_shutdown(void) {
 queue_lock();
 if(!active) {queue_unlock();return -EINVAL;}
 stopping=1;checked(pthread_cond_signal(&ready));queue_unlock();
 int e=pthread_join(writer,NULL);if(e) return -e;
 int close_error=fclose(file)==EOF ? -EIO:0;
 queue_lock();active=0;if(close_error) stats.io_error=close_error;int result=stats.io_error;queue_unlock();
 return result;
}
