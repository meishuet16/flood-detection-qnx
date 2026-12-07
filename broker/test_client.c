/* P3 acceptance entry point. Suites remain separate to keep each workload bounded. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc,char **argv) {
 const char *suite=argc>1 ? argv[1]:"security",*binary=NULL,*mode=NULL;
 if(!strcmp(suite,"security"))binary="security_client";
 else if(!strcmp(suite,"concurrent")){binary="security_client";mode="concurrent";}
 else if(!strcmp(suite,"telemetry"))binary="telemetry_test_client";
 else if(!strcmp(suite,"subscription"))binary="event_test_client";
 else if(!strcmp(suite,"subscriber-hold")){binary="event_test_client";mode="hold";}
 else if(!strcmp(suite,"timeout"))binary="recovery_test_client";
 else if(!strcmp(suite,"reconnect")){binary="recovery_test_client";mode="reconnect";}
 else if(!strcmp(suite,"pending")){binary="recovery_test_client";mode="pending";}
 else {fprintf(stderr,"Usage: test_client [security|concurrent|telemetry|subscription|subscriber-hold|timeout|reconnect|pending]\n");return 2;}
 const char *slash=strrchr(argv[0],'/');size_t prefix=slash ? (size_t)(slash-argv[0]+1):0;
 char path[512];int n=snprintf(path,sizeof(path),"%.*s%s",(int)prefix,argv[0],binary);
 if(n<0 || (size_t)n>=sizeof(path))return 2;
 char *args[]={(char *)path,(char *)mode,NULL};execv(path,args);perror("exec P3 suite");return 1;
}
