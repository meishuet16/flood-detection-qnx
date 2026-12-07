#ifndef BROKER_EVENTS_H
#define BROKER_EVENTS_H
#include "flood_msg.h"
int broker_events_init(void);
int broker_events_shutdown(void);
unsigned broker_events_log_drops(void);
#ifdef P3_EVENT_TEST_HOOKS
void broker_events_test_emit_log(void);
#endif
/* Called only after ordered validation; pure bounded copies under private lock. */
int broker_events_accept(const flood_hdr_t *h,const sensor_rec_t *record,void *context);
typedef struct {int scoid;rcvid_t rcvid;uint64_t now;const struct sigevent *event;} broker_event_context_t;
/* Companion tuple is untrusted until matched to an accepted record from the
 * same server-side connection. */
void broker_events_anomaly(int scoid,uint32_t seq,int level,uint64_t now);
void broker_events_reject(int scoid,uint32_t seq,uint64_t now);
int broker_events_disconnect(int scoid);
#endif
