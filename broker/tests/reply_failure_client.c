#include "flood_msg.h"
#include "crc32.h"
#include "rt_util.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>

#define SENSOR_TOKEN 0x735431u
#define TELEMETRY_TOKEN 0x735433u

static int open_broker(void) {
 int connection=name_open(BROKER_NAME,0);
 assert(connection>=0);
 return connection;
}

static flood_sensor_msg_t sensor_request(uint32_t sequence) {
 flood_sensor_msg_t request={0};
 request.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=FLOOD_VERSION,
  .kind=MSG_SENSOR,.src_id=SRC_SENSOR,.seq=sequence,.token=SENSOR_TOKEN,
  .len=sizeof(request.rec)};
 assert(!rt_now_ns(&request.h.ts_ns));
 request.rec=(sensor_rec_t){.sample_ts_ns=request.h.ts_ns,.seq=sequence,
  .level_mm=1234,.risk=1};
 assert(!flood_message_crc(&request.h,&request.rec,sizeof(request.rec),&request.h.crc));
 return request;
}

static flood_reply_t send_sensor(int connection,const flood_sensor_msg_t *request) {
 flood_reply_t reply={0};
 /* QNX MsgSend returns status; the response is written to reply. */
 assert(MsgSend(connection,request,sizeof(*request),&reply,sizeof(reply))==0);
 return reply;
}

static flood_telemetry_reply_t query(int connection,uint32_t sequence) {
 flood_hdr_t request={.type=FLOOD_MSG_TYPE,.version=FLOOD_VERSION,
  .kind=MSG_TELEMETRY_REQ,.src_id=SRC_TELEMETRY,.seq=sequence,
  .token=TELEMETRY_TOKEN};
 assert(!rt_now_ns(&request.ts_ns));
 assert(!flood_message_crc(&request,NULL,0,&request.crc));
 flood_telemetry_reply_t reply={0};
 assert(MsgSend(connection,&request,sizeof(request),&reply,sizeof(reply))==0);
 assert(reply.reply.status==0 && reply.reply.seq_ack==sequence);
 return reply;
}

static int send_and_wait(void) {
 int connection=open_broker();
 flood_sensor_msg_t request=sensor_request(1);
 puts("SENDER_READY");fflush(stdout);
 flood_reply_t reply=send_sensor(connection,&request);
 printf("UNEXPECTED_REPLY status=%d seq=%u\n",reply.status,reply.seq_ack);
 (void)name_close(connection);
 return 1;
}

static int verify_state(void) {
 int connection=open_broker();
 flood_telemetry_reply_t first=query(connection,1);
 assert(first.has_sensor==1 && first.latest_sensor.seq==1 &&
        first.latest_sensor.level_mm==1234 && first.high_seq[0]==1 &&
        first.accepted==2 && first.rejected==0);
 puts("CASE accepted_update_survives_missing_reply expected=accepted_once actual=accepted_once PASS");

 flood_sensor_msg_t duplicate=sensor_request(1);
 flood_reply_t rejection=send_sensor(connection,&duplicate);
 assert(rejection.status==E_REPLAY && rejection.seq_ack==0);
 flood_telemetry_reply_t final=query(connection,2);
 assert(final.has_sensor==1 && final.latest_sensor.seq==1 &&
        final.latest_sensor.level_mm==1234 && final.high_seq[0]==1 &&
        final.accepted==3 && final.rejected==1 &&
        final.rejected_by_code[4]==1 && final.duplicates==1);
 printf("REPLY_FAILURE_STATE accepted=%llu rejected=%llu duplicate=%llu latest_seq=%u latest_level=%d high_sensor=%u\n",
  (unsigned long long)final.accepted,(unsigned long long)final.rejected,
  (unsigned long long)final.duplicates,final.latest_sensor.seq,
  final.latest_sensor.level_mm,final.high_seq[0]);
 puts("CASE resend_after_missing_ack expected=E_REPLAY actual=E_REPLAY PASS");
 assert(!name_close(connection));
 return 0;
}

int main(int argc,char **argv) {
 assert(argc>=2);
 if(!strcmp(argv[1],"send") && argc==2) return send_and_wait();
 if(!strcmp(argv[1],"verify") && argc==2) return verify_state();
 fprintf(stderr,"usage: %s send|verify\n",argv[0]);
 return 2;
}
