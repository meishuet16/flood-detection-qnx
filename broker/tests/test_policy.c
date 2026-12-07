#include "policy.h"
#include "crc32.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
int main(void) {
 const uint16_t sources[]={SRC_SENSOR,SRC_ACTUATOR,SRC_TELEMETRY,SRC_HARNESS,99};
 for(unsigned i=0;i<5;++i) for(uint16_t kind=1;kind<=7;++kind) {
  int allowed=(sources[i]==SRC_SENSOR && kind<=3) || (sources[i]==SRC_TELEMETRY && (kind==4 || kind==5));
  assert(broker_policy_check(sources[i],kind)==(allowed ? 0:E_POLICY));
 }
 broker_state_t state;broker_tokens_t tokens={{0x735431,0x735432,0x735433,0x735439}};
 assert(!broker_state_init(&state));
 for(uint16_t kind=MSG_ALERT;kind<=MSG_HEARTBEAT;++kind) {
  flood_hdr_t message={.type=FLOOD_MSG_TYPE,.version=FLOOD_VERSION,
   .kind=kind,.src_id=SRC_SENSOR,.seq=1,.token=tokens.value[0],.len=0};
  struct timespec now;assert(!clock_gettime(CLOCK_MONOTONIC,&now));
  message.ts_ns=(uint64_t)now.tv_sec*1000000000ULL+(uint64_t)now.tv_nsec;
  assert(!flood_message_crc(&message,NULL,0,&message.crc));
  flood_hdr_t parsed;broker_state_view_t view;
  int status=broker_security_dispatch(&state,&tokens,&message,sizeof(message),
   sizeof(message),sizeof(message),message.ts_ns,sizeof(flood_reply_t),
   &parsed,&view,NULL,NULL);
  assert(status==ENOTSUP);
  assert(view.accepted==0 && view.rejected==0 && view.high_seq[0]==0);
 }
 assert(!broker_state_destroy(&state));
 puts("PASS exact policy table, no extra source privileges and unconditional ACTUATE rejection");return 0;
}
