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
 /* Establish real accepted state before sending reserved operations. */
 struct timespec now;assert(!clock_gettime(CLOCK_MONOTONIC,&now));
 uint64_t now_ns=(uint64_t)now.tv_sec*1000000000ULL+(uint64_t)now.tv_nsec;
 flood_sensor_msg_t sensor={0};
 sensor.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=FLOOD_VERSION,
  .kind=MSG_SENSOR,.src_id=SRC_SENSOR,.seq=10,.token=tokens.value[0],
  .ts_ns=now_ns,.len=sizeof(sensor.rec)};
 sensor.rec=(sensor_rec_t){.sample_ts_ns=now_ns,.seq=10,.level_mm=2100};
 assert(!flood_message_crc(&sensor.h,&sensor.rec,sizeof(sensor.rec),&sensor.h.crc));
 flood_hdr_t parsed;broker_state_view_t view;
 int status=broker_security_dispatch(&state,&tokens,&sensor,sizeof(sensor),
  sizeof(sensor),sizeof(sensor),now_ns,sizeof(flood_reply_t),&parsed,&view,NULL,NULL);
 assert(status==0 && view.accepted==1 && view.high_seq[0]==10);
 assert(view.has_sensor && view.latest.seq==10 && view.latest.level_mm==2100);
 for(uint16_t kind=MSG_ALERT;kind<=MSG_HEARTBEAT;++kind) {
  flood_hdr_t message={.type=FLOOD_MSG_TYPE,.version=FLOOD_VERSION,
   .kind=kind,.src_id=SRC_SENSOR,.seq=(uint32_t)(100+kind),
   .token=tokens.value[0],.len=0};
  assert(!clock_gettime(CLOCK_MONOTONIC,&now));
  message.ts_ns=(uint64_t)now.tv_sec*1000000000ULL+(uint64_t)now.tv_nsec;
  assert(!flood_message_crc(&message,NULL,0,&message.crc));
  status=broker_security_dispatch(&state,&tokens,&message,sizeof(message),
   sizeof(message),sizeof(message),message.ts_ns,sizeof(flood_reply_t),
   &parsed,&view,NULL,NULL);
  assert(status==ENOTSUP);
  assert(view.accepted==1 && view.rejected==0 && view.high_seq[0]==10);
  assert(view.has_sensor && view.latest.seq==10 && view.latest.level_mm==2100);
  assert(view.duplicates==0 && view.out_of_order==0);
 }
 /* A sequence below the unsupported requests must still be accepted. */
 assert(!clock_gettime(CLOCK_MONOTONIC,&now));
 now_ns=(uint64_t)now.tv_sec*1000000000ULL+(uint64_t)now.tv_nsec;
 sensor.h.seq=11;sensor.h.ts_ns=now_ns;
 sensor.rec=(sensor_rec_t){.sample_ts_ns=now_ns,.seq=11,.level_mm=2200};
 assert(!flood_message_crc(&sensor.h,&sensor.rec,sizeof(sensor.rec),&sensor.h.crc));
 status=broker_security_dispatch(&state,&tokens,&sensor,sizeof(sensor),
  sizeof(sensor),sizeof(sensor),now_ns,sizeof(flood_reply_t),&parsed,&view,NULL,NULL);
 assert(status==0 && view.accepted==2 && view.rejected==0 && view.high_seq[0]==11);
 assert(view.latest.seq==11 && view.latest.level_mm==2200);
 assert(!broker_state_destroy(&state));
 puts("PASS exact policy ACL, reserved ENOTSUP state isolation and unconditional ACTUATE rejection");return 0;
}
