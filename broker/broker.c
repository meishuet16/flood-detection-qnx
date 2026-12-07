/* Phase 2 service lifecycle; application security arrives in a later phase. */
#include "flood_cfg.h"
#include "rt_util.h"
#include "tlog.h"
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
int main(int argc,char **argv) {
 broker_options_t o;
 if(options(argc,argv,&o)) {fprintf(stderr,"Invalid broker arguments\n");return 2;}
 struct sigaction action;memset(&action,0,sizeof(action));action.sa_handler=stop_signal;
 if(sigemptyset(&action.sa_mask)==-1 || sigaction(SIGTERM,&action,NULL)==-1 || sigaction(SIGINT,&action,NULL)==-1) {perror("sigaction");return 1;}
 if(mkdir(o.log_dir,0700)==-1 && errno!=EEXIST) {perror("mkdir log");return 1;}
 int e=tlog_init(o.log_dir,"broker");if(e) {fprintf(stderr,"tlog_init=%d\n",e);return 1;}
 name_attach_t *service=name_attach(NULL,BROKER_NAME,0);
 if(!service) {perror("name_attach");(void)tlog_shutdown();return 1;}
 printf("BROKER_READY name=%s chid=%d mode=%d duration=%u seed=%u scenario=%s test_handshake=%d\n",BROKER_NAME,service->chid,o.mode,o.duration,o.seed,o.scenario,o.test_handshake);fflush(stdout);
 uint64_t now=0,start=0;int result=0;
 if(rt_now_ns(&start)) result=1;
 while(!result && !interrupted) {
  if(rt_now_ns(&now)) {result=1;break;}
  if(now-start>=(uint64_t)o.duration*1000000000ULL) break;
  struct timespec pause={0,50000000};
  if(nanosleep(&pause,NULL)==-1 && errno!=EINTR) {perror("nanosleep");result=1;}
 }
 if(name_detach(service,0)==-1) {perror("name_detach");result=1;}
 if(tlog_shutdown()) result=1;
 printf("BROKER_STOP result=%d\n",result);return result;
}
