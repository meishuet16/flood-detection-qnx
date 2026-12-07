/* P3-owned integration probe, explicitly not a P4 production implementation. */
#include "flood_msg.h"
#include "rt_util.h"
#include "crc32.h"
#include "../test_assert.h"
#include <sys/dispatch.h>
#include <string.h>
#include <stdio.h>
int main(int argc,char **argv) {
 (void)argc;(void)argv;
 assert(!rt_set_sched(SCHED_FIFO,10));
 int channel=ChannelCreate(0);assert(channel>=0);
 int pulse=ConnectAttach(0,0,channel,_NTO_SIDE_CHANNEL,0);assert(pulse>=0);
 int co=name_open(BROKER_NAME,0);assert(co>=0);
 struct sigevent event;SIGEV_PULSE_INIT(&event,pulse,10,PULSE_ANOMALY,0);SIGEV_MAKE_UPDATEABLE(&event);
 assert(!MsgRegisterEvent(&event,co));
 flood_subscribe_msg_t message={0};message.h=(flood_hdr_t){.type=FLOOD_MSG_TYPE,.version=1,.kind=MSG_SUBSCRIBE,.src_id=SRC_TELEMETRY,.seq=1,.token=0x735433,.len=sizeof(event)};
 message.event=event;assert(!rt_now_ns(&message.h.ts_ns));
 assert(!flood_message_crc(&message.h,&message.event,sizeof(event),&message.h.crc));
 flood_reply_t reply;assert(!MsgSend(co,&message,sizeof(message),&reply,sizeof(reply)) && !reply.status);
 puts("SUBSCRIBE_READY");fflush(stdout);
 uint64_t timeout=4000000000ULL;assert(!TimerTimeout(CLOCK_MONOTONIC,_NTO_TIMEOUT_RECEIVE,NULL,&timeout,NULL));
 struct _pulse notification;assert(!MsgReceivePulse(channel,&notification,sizeof(notification),NULL));
 assert(notification.code==PULSE_ANOMALY && notification.value.sival_int>=0 && notification.value.sival_int<=10000);
 printf("CASE real_P1_registered_notification expected=water_mm actual=%d PASS (P3-owned subscriber, not P4)\n",notification.value.sival_int);
 assert(!MsgUnregisterEvent(&event));assert(!name_close(co));assert(!ConnectDetach(pulse));assert(!ChannelDestroy(channel));return 0;
}
