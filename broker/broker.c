/* Native QNX broker for validated sensor, telemetry and registered-event IPC. */
#include "flood_cfg.h"
#include "rt_util.h"
#include "tlog.h"
#include "test_protocol.h"
#include "policy.h"
#include "events.h"
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/stat.h>
#include <time.h>

typedef struct {
 run_mode_t mode;
 unsigned duration,seed;
 char scenario[32],log_dir[128];
 int test_handshake;
} broker_options_t;
static volatile sig_atomic_t interrupted;
static void stop_signal(int sig) { (void)sig; interrupted=1; }
static int number(const char *s,unsigned long max,unsigned *out) {
 char *end; errno=0;
 if(!*s || *s=='-') return -EINVAL;
 unsigned long n=strtoul(s,&end,10);
 if(errno || *end || n>max) return -EINVAL;
 *out=(unsigned)n;return 0;
}
static int options(int argc,char **argv,broker_options_t *o) {
 *o=(broker_options_t){.mode=MODE_RESOLUTION,.duration=60,.seed=42,.scenario="normal",.log_dir="/tmp/flood_logs"};
 for(int i=1;i<argc;++i) {
  const char *a=argv[i];
  if(!strncmp(a,"--mode=",7)) {
   if(!strcmp(a+7,"baseline")) o->mode=MODE_BASELINE;
   else if(!strcmp(a+7,"pi_only")) o->mode=MODE_PI_ONLY;
   else if(!strcmp(a+7,"resolution")) o->mode=MODE_RESOLUTION;
   else return -EINVAL;
  } else if(!strncmp(a,"--duration=",11)) {if(number(a+11,3600,&o->duration)||!o->duration) return -EINVAL;}
  else if(!strncmp(a,"--seed=",7)) {if(number(a+7,UINT32_MAX,&o->seed)) return -EINVAL;}
  else if(!strncmp(a,"--scenario=",11)) {if(!a[11]||strlen(a+11)>=sizeof(o->scenario)) return -EINVAL;strcpy(o->scenario,a+11);}
  else if(!strncmp(a,"--log=",6)) {if(!a[6]||strlen(a+6)>=sizeof(o->log_dir)) return -EINVAL;strcpy(o->log_dir,a+6);}
  else if(!strcmp(a,"--test-handshake")) o->test_handshake=1;
  else return -EINVAL;
 }
 return 0;
}
typedef struct {int chid,id,allow_test;} worker_args_t;
static _Atomic int stopping,worker_error;
static _Atomic unsigned ready_workers;
static _Atomic unsigned replies,transport_errors,terminal_failures,log_drops,cancelled,abandoned;
static _Atomic unsigned active_requests,max_active,handled[2];
static broker_state_t application_state;
static broker_tokens_t source_tokens;
static void audit(const char *event,uint32_t seq,int64_t a,int64_t b,const char *note) {
 int e=tlog_emit("server",event,seq,a,b,note);
 if(e) atomic_fetch_add(&log_drops,1);
}
static _Thread_local uint64_t timing_cpu,timing_elapsed;
static _Thread_local uint32_t timing_seq;
static _Thread_local unsigned timing_kind,timing_source;
static _Thread_local int timing_priority,timing_active;
static int cpu_now(uint64_t *out) {
 struct timespec t;if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)==-1)return errno;
 *out=(uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;return 0;
}
static void timing_end(void) {
 if(!timing_active)return;
 uint64_t cpu=0,elapsed=0;int error=cpu_now(&cpu);
 if(!error)error=rt_now_ns(&elapsed);
 timing_active=0;
 if(error || cpu<timing_cpu || elapsed<timing_elapsed){atomic_store(&worker_error,error ? error:EIO);return;}
 char note[160];int n=snprintf(note,sizeof(note),"lock_scope_ns=%llu lock_scope_available=%d priority=%d kind=%u src=%u",(unsigned long long)broker_lock_timing_ns(),broker_lock_timing_available(),timing_priority,timing_kind,timing_source);
 if(n<0 || (size_t)n>=sizeof(note)){atomic_store(&worker_error,EIO);return;}
 audit("TIMING",timing_seq,(int64_t)(cpu-timing_cpu),(int64_t)(elapsed-timing_elapsed),note);
}
#ifdef P3_TEST_REPLY_GATE
static _Atomic int test_reply_failure_injected;
/* Deterministic test-only rendezvous after MsgInfo and before MsgReply. This
 * code is absent from the production broker build. */
static void test_reply_gate(void) {
 const char *directory=getenv("P3_TEST_REPLY_GATE_DIR");
 if(!directory || !*directory) return;
 char entered[512],release[512];
 int a=snprintf(entered,sizeof(entered),"%s/before_reply",directory);
 int b=snprintf(release,sizeof(release),"%s/release",directory);
 if(a<0 || (size_t)a>=sizeof(entered) || b<0 || (size_t)b>=sizeof(release)) return;
 FILE *marker=fopen(entered,"w");if(marker)fclose(marker);
 const struct timespec tick={0,1000000L};
 for(unsigned i=0;i<3000u && access(release,F_OK)!=0;++i) {
  while(nanosleep(&tick,NULL)==-1 && errno==EINTR) {}
 }
}
#endif
/* A request is owned by the receiving worker until this single terminal call.
 * Failed terminal operations are recorded, never retried with a second reply. */
static void finish(rcvid_t rcvid,int error,const void *reply,size_t length) {
 struct _msg_info pending;
 if(MsgInfo(rcvid,&pending)==-1) {
  int e=errno;
  if(e==ESRCH || e==EBADF) {atomic_fetch_add(&abandoned,1);audit("CLIENT_GONE",0,e,0,"owner releases stale request");}
  else {atomic_fetch_add(&terminal_failures,1);audit("REPLY_FAIL",0,e,0,"MsgInfo failed");}
  timing_end();atomic_fetch_sub(&active_requests,1);return;
 }
 if(pending.flags&_NTO_MI_UNBLOCK_REQ) {error=ETIMEDOUT;atomic_fetch_add(&cancelled,1);audit("REQUEST_CANCEL",0,rcvid,error,"owner observes kernel unblock flag");}
#ifdef P3_TEST_REPLY_GATE
 int injected_reply_failure=0;rcvid_t terminal_rcvid=rcvid;
 if(timing_kind==MSG_SENSOR && timing_seq==1) {
  int expected=0;
  if(atomic_compare_exchange_strong(&test_reply_failure_injected,&expected,1)) {
   test_reply_gate();
   if(!error && getenv("P3_TEST_FORCE_REPLY_ESRCH")) {
    terminal_rcvid=(rcvid_t)-1;injected_reply_failure=1;
   }
  }
 }
#endif
 int rc=error ? MsgError(rcvid,error):MsgReply(
#ifdef P3_TEST_REPLY_GATE
  terminal_rcvid,
#else
  rcvid,
#endif
  0,reply,length);
 if(rc==-1) {
  int e=errno;
#ifdef P3_TEST_REPLY_GATE
  if(injected_reply_failure) {atomic_fetch_add(&abandoned,1);audit("REPLY_FAIL",timing_seq,e,0,"test injected invalid rcvid after accepted state update; sender canceled");}
  else
#endif
  if(e==ESRCH || e==EBADF) {atomic_fetch_add(&abandoned,1);audit("CLIENT_GONE",0,e,0,"client left during terminal operation");}
  else {atomic_fetch_add(&terminal_failures,1);audit("REPLY_FAIL",0,e,0,"terminal call failed");}
 } else if(error) atomic_fetch_add(&transport_errors,1);
 else atomic_fetch_add(&replies,1);
 timing_end();atomic_fetch_sub(&active_requests,1);
}
static void *server(void *arg) {
 worker_args_t *w=arg;
 int startup=rt_print_self(w->id ? "broker-server-1":"broker-server-0",SCHED_FIFO,PRIO_BROKER);
 if(startup) {atomic_store(&worker_error,-startup);return NULL;}
 atomic_fetch_add(&ready_workers,1);
 while(!atomic_load(&stopping)) {
  union {struct _pulse pulse;uint16_t type;unsigned char bytes[P3_TEST_BUFFER_SIZE];} buffer;
  struct _msg_info info;memset(&buffer,0,sizeof(buffer));memset(&info,0,sizeof(info));
  uint64_t timeout=100000000ULL;
  if(TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_RECEIVE,NULL,&timeout,NULL)==-1) {atomic_store(&worker_error,errno);break;}
  rcvid_t rcvid=MsgReceive(w->chid,&buffer,sizeof(buffer),&info);
  if(rcvid==-1) {if(errno==ETIMEDOUT || errno==EINTR) continue;atomic_store(&worker_error,errno);break;}
  if(rcvid==0) {
   if(buffer.pulse.code==_PULSE_CODE_DISCONNECT) {
    int rc=broker_events_disconnect(buffer.pulse.scoid);
    audit("DISCONNECT",0,buffer.pulse.scoid,rc,"kernel disconnect");
   } else if(buffer.pulse.code==_PULSE_CODE_UNBLOCK) {
    /* Never terminal-reply from the pulse receiver: its rcvid may be stale.
     * The unique request owner checks MsgInfo flags before its terminal call. */
    struct _msg_info pending;
    int valid=MsgInfo((rcvid_t)buffer.pulse.value.sival_long,&pending)==0;
    audit("UNBLOCK",0,buffer.pulse.value.sival_long,valid ? !!(pending.flags&_NTO_MI_UNBLOCK_REQ):-1,"owner-only cancellation; no pulse-side reply");
   } else if(buffer.pulse.code==PULSE_ANOMALY) {
    audit("ANOMALY_HINT",0,buffer.pulse.scoid,buffer.pulse.value.sival_int,"level-only pulse retained for diagnostics; cannot notify");
   } else if(buffer.pulse.code==PULSE_ANOMALY_SEQ) {
    uint64_t packed=0,now=0;long value=buffer.pulse.value.sival_long;
    memcpy(&packed,&value,sizeof(packed));
    uint32_t seq=(uint32_t)(packed>>32);int32_t level=(int32_t)(uint32_t)packed;
    if(!rt_now_ns(&now))broker_events_anomaly(buffer.pulse.scoid,seq,level,now);
    audit("ANOMALY_MARKER",seq,buffer.pulse.scoid,level,"sequence and level remain untrusted until accepted sensor matches");
   } else audit("PULSE",0,buffer.pulse.code,buffer.pulse.value.sival_int,"no application action");
   continue;
  }
  timing_active=0;broker_lock_timing_reset();timing_seq=0;timing_source=0;timing_kind=0;timing_priority=0;
  unsigned active=atomic_fetch_add(&active_requests,1)+1;
  unsigned high=atomic_load(&max_active);
  while(active>high && !atomic_compare_exchange_weak(&max_active,&high,active)) {}
  atomic_fetch_add(&handled[w->id],1);
  uint64_t cpu_start=0,elapsed_start=0;int clock_error=cpu_now(&cpu_start);
  if(!clock_error)clock_error=rt_now_ns(&elapsed_start);
  if(clock_error){atomic_store(&worker_error,clock_error);finish(rcvid,EIO,NULL,0);continue;}
  timing_cpu=cpu_start;timing_elapsed=elapsed_start;timing_active=1;
  int received_policy=0,received_priority=0;
  int scheduling_error=rt_get_sched(&received_policy,&received_priority);
  struct _client_info peer;memset(&peer,0,sizeof(peer));
  int peer_error=ConnectClientInfo(info.scoid,&peer,0)==-1 ? errno:0;
  flood_hdr_t audit_header={0};
  if(info.msglen>=(ssize_t)sizeof(audit_header)) memcpy(&audit_header,&buffer,sizeof(audit_header));
  timing_seq=audit_header.seq;timing_kind=audit_header.kind;timing_source=audit_header.src_id;timing_priority=received_priority;
  char detail[160];
  int formatted=snprintf(detail,sizeof(detail),"worker=%d rcvid=%lld policy=%d priority=%d scoid=%d kind=%u src=%u pid=%ld uid=%lu peer_error=%d",w->id,(long long)rcvid,received_policy,received_priority,info.scoid,audit_header.kind,audit_header.src_id,peer_error ? -1L:(long)peer.pid,peer_error ? 0UL:(unsigned long)peer.cred.euid,peer_error);
  if(formatted<0 || (size_t)formatted>=sizeof(detail) || scheduling_error) {finish(rcvid,EIO,NULL,0);atomic_store(&worker_error,EIO);continue;}
  audit("MSG_RX",audit_header.seq,info.msglen,info.srcmsglen,detail);
  if(info.msglen>=(ssize_t)sizeof(uint16_t) && buffer.type==_IO_CONNECT) {finish(rcvid,0,NULL,0);continue;}
  if(info.msglen>=(ssize_t)sizeof(uint16_t) && buffer.type==P3_TEST_TYPE) {
   if(!w->allow_test) {finish(rcvid,ENOSYS,NULL,0);continue;}
   if(info.srcmsglen>(ssize_t)sizeof(buffer)) {finish(rcvid,EMSGSIZE,NULL,0);continue;}
   if(info.srcmsglen!=sizeof(p3_test_request_t) || info.msglen!=sizeof(p3_test_request_t)) {finish(rcvid,EBADMSG,NULL,0);continue;}
   p3_test_request_t request;memcpy(&request,&buffer,sizeof(request));
   if(request.version!=P3_TEST_VERSION || request.delay_ms>P3_TEST_MAX_DELAY_MS) {finish(rcvid,EINVAL,NULL,0);continue;}
   if(info.dstmsglen<(ssize_t)sizeof(p3_test_reply_t)) {finish(rcvid,EMSGSIZE,NULL,0);continue;}
   p3_test_reply_t reply={.nonce=request.nonce,.worker=w->id};
   reply.policy=received_policy;reply.priority=received_priority;
   if(request.delay_ms) {struct timespec delay={0,(long)request.delay_ms*1000000L};while(nanosleep(&delay,&delay)==-1) {if(errno!=EINTR) {atomic_store(&worker_error,errno);break;}}}
   finish(rcvid,0,&reply,sizeof(reply));continue;
  }
  if(info.msglen>=(ssize_t)sizeof(uint16_t) && buffer.type<=_IO_MAX) {finish(rcvid,ENOSYS,NULL,0);continue;}
  if(info.dstmsglen<(ssize_t)sizeof(flood_reply_t)) {finish(rcvid,EMSGSIZE,NULL,0);continue;}
  struct _msg_info current;
  if(MsgInfo(rcvid,&current)==-1 || (current.flags&_NTO_MI_UNBLOCK_REQ)) {finish(rcvid,ETIMEDOUT,NULL,0);continue;}
  uint64_t decision_time;
  if(rt_now_ns(&decision_time)) {finish(rcvid,EIO,NULL,0);continue;}
  flood_hdr_t header={0};broker_state_view_t view={0};
  /* Pass an address only. The hook copies event bytes after all ordered
   * structure/token/replay/freshness/policy checks have succeeded. */
  broker_event_context_t event_context={info.scoid,rcvid,decision_time,(const struct sigevent *)(const void *)(buffer.bytes+sizeof(flood_hdr_t))};
  int status=broker_security_dispatch(&application_state,&source_tokens,&buffer,sizeof(buffer),info.msglen,info.srcmsglen,decision_time,(size_t)info.dstmsglen,&header,&view,broker_events_accept,&event_context);
  if(status!=0 && header.kind==MSG_SENSOR)
   broker_events_reject(info.scoid,header.seq,decision_time);
  int n=snprintf(detail,sizeof(detail),"src=%u code=%d reason=%s pid=%ld uid=%lu peer_error=%d",header.src_id,status,broker_reject_reason(status),peer_error ? -1L:(long)peer.pid,peer_error ? 0UL:(unsigned long)peer.cred.euid,peer_error);
  if(n<0 || (size_t)n>=sizeof(detail)) {atomic_store(&worker_error,EIO);}
  audit(status>0 ? "MSG_UNSUPPORTED":status ? "MSG_REJ":"MSG_OK",header.seq,header.src_id,status,detail);
  if(!status && header.kind==MSG_TELEMETRY_REQ) {
   flood_telemetry_reply_t snapshot;memset(&snapshot,0,sizeof(snapshot));snapshot.reply.seq_ack=header.seq;
   snapshot.snapshot_version=1;snapshot.snapshot_bytes=sizeof(snapshot);
   if(rt_now_ns(&snapshot.snapshot_ts_ns)) {finish(rcvid,EIO,NULL,0);continue;}
   snapshot.has_sensor=(uint32_t)view.has_sensor;snapshot.latest_sensor=view.latest;
   memcpy(snapshot.high_seq,view.high_seq,sizeof(snapshot.high_seq));
   snapshot.accepted=view.accepted;snapshot.rejected=view.rejected;
   memcpy(snapshot.rejected_by_code,view.reject_code,sizeof(snapshot.rejected_by_code));
   snapshot.duplicates=view.duplicates;snapshot.out_of_order=view.out_of_order;
   finish(rcvid,0,&snapshot,sizeof(snapshot));
  } else if(status>0) finish(rcvid,status,NULL,0);
  else {flood_reply_t reply={.status=status,.seq_ack=status ? 0:header.seq};finish(rcvid,0,&reply,sizeof(reply));}

 }
 return NULL;
}
int main(int argc,char **argv) {
 broker_options_t o;
 if(options(argc,argv,&o)) {fprintf(stderr,"Invalid broker arguments\n");return 2;}
 int init_error=broker_tokens_load(&source_tokens);
 if(init_error) {fprintf(stderr,"Invalid demonstration-token configuration\n");return 2;}
 init_error=broker_state_init(&application_state);
 if(init_error) {fprintf(stderr,"state init error=%d\n",init_error);return 1;}
 struct sigaction action;memset(&action,0,sizeof(action));action.sa_handler=stop_signal;
 if(sigemptyset(&action.sa_mask)==-1 || sigaction(SIGTERM,&action,NULL)==-1 || sigaction(SIGINT,&action,NULL)==-1) {perror("sigaction");(void)broker_state_destroy(&application_state);return 1;}
 if(mkdir(o.log_dir,0700)==-1 && errno!=EEXIST) {perror("mkdir log");(void)broker_state_destroy(&application_state);return 1;}
 int e=tlog_init(o.log_dir,"broker");if(e) {fprintf(stderr,"tlog_init=%d\n",e);(void)broker_state_destroy(&application_state);return 1;}
 name_attach_t *service=name_attach(NULL,BROKER_NAME,0);
 if(!service) {perror("name_attach");(void)tlog_shutdown();(void)broker_state_destroy(&application_state);return 1;}
 int event_error=broker_events_init();
 if(event_error) {fprintf(stderr,"event init error=%d\n",event_error);name_detach(service,0);tlog_shutdown();broker_state_destroy(&application_state);return 1;}
 worker_args_t args[2];pthread_t threads[2];unsigned created=0;
 atomic_store(&ready_workers,0u);
 pthread_attr_t attributes;int attr_ready=0;
 int create_error=pthread_attr_init(&attributes);if(!create_error) attr_ready=1;
 struct sched_param nominal={0};nominal.sched_priority=PRIO_BROKER;
 if(!create_error) create_error=pthread_attr_setinheritsched(&attributes,PTHREAD_EXPLICIT_SCHED);
 if(!create_error) create_error=pthread_attr_setschedpolicy(&attributes,SCHED_FIFO);
 if(!create_error) create_error=pthread_attr_setschedparam(&attributes,&nominal);
 for(unsigned i=0;!create_error && i<2;++i) {
  args[i]=(worker_args_t){.chid=service->chid,.id=(int)i,.allow_test=o.test_handshake};
  create_error=pthread_create(&threads[i],&attributes,server,&args[i]);
  if(!create_error) ++created;
 }
 if(attr_ready) {int e=pthread_attr_destroy(&attributes);if(e && !create_error) create_error=e;}
 if(create_error) fprintf(stderr,"worker creation error=%d\n",create_error);
 uint64_t now=0,start=0,startup_start=0;int result=create_error ? 1:0;
 if(!result && rt_now_ns(&startup_start)) result=1;
 while(!result && atomic_load(&ready_workers)<created && !atomic_load(&worker_error)) {
  if(rt_now_ns(&now) || now-startup_start>=2000000000ULL) {
   atomic_store(&worker_error,ETIMEDOUT);result=1;break;
  }
  struct timespec pause={0,1000000};
  if(nanosleep(&pause,NULL)==-1 && errno!=EINTR) {atomic_store(&worker_error,errno);result=1;}
 }
 if(created!=2 || atomic_load(&worker_error)) result=1;
 if(!result) {
  printf("BROKER_READY name=%s chid=%d mode=%d duration=%u seed=%u scenario=%s test_handshake=%d workers=%u event_delivery=ready\n",BROKER_NAME,service->chid,o.mode,o.duration,o.seed,o.scenario,o.test_handshake,created);fflush(stdout);
  if(rt_now_ns(&start)) result=1;
 }
 while(!result && !interrupted && !atomic_load(&worker_error)) {
  if(rt_now_ns(&now)) {result=1;break;}
  if(now-start>=(uint64_t)o.duration*1000000000ULL) break;
  struct timespec pause={0,50000000};
  if(nanosleep(&pause,NULL)==-1 && errno!=EINTR) {perror("nanosleep");result=1;}
 }
 atomic_store(&stopping,1);
 for(unsigned i=0;i<created;++i) {int e=pthread_join(threads[i],NULL);if(e) {fprintf(stderr,"join error=%d\n",e);result=1;}}
 printf("BROKER_POOL created=%u handled0=%u handled1=%u max_active=%u\n",created,atomic_load(&handled[0]),atomic_load(&handled[1]),atomic_load(&max_active));
 if(atomic_load(&worker_error) || atomic_load(&terminal_failures)) result=1;
 if(broker_events_shutdown()) result=1;
 unsigned audit_drops=atomic_load(&log_drops),event_drops=broker_events_log_drops();
 printf("BROKER_COUNTS replies=%u errors=%u terminal_failures=%u log_drops=%u audit_log_drops=%u event_log_drops=%u\n",atomic_load(&replies),atomic_load(&transport_errors),atomic_load(&terminal_failures),audit_drops+event_drops,audit_drops,event_drops);
 printf("BROKER_RECOVERY cancelled=%u abandoned=%u\n",atomic_load(&cancelled),atomic_load(&abandoned));
 if(name_detach(service,0)==-1) {perror("name_detach");result=1;}
 broker_state_view_t final={0};
 if(broker_state_read(&application_state,&final)) result=1;
 else printf("SECURITY_STATE accepted=%llu rejected=%llu duplicate=%llu old=%llu latest_seq=%u latest_level=%d high_sensor=%u\n",(unsigned long long)final.accepted,(unsigned long long)final.rejected,(unsigned long long)final.duplicates,(unsigned long long)final.out_of_order,final.latest.seq,final.latest.level_mm,final.high_seq[0]);
 printf("SECURITY_REJECT_COUNTS");
 for(unsigned i=0;i<8;++i) printf(" code%u=%llu",i+1,(unsigned long long)final.reject_code[i]);
 printf("\n");
 if(broker_state_destroy(&application_state)) result=1;
 if(tlog_shutdown()) result=1;
 printf("BROKER_STOP result=%d\n",result);return result;
}
