#ifndef BROKER_EVENTS_H
#define BROKER_EVENTS_H
#include "flood_msg.h"
int broker_events_init(void);
int broker_events_shutdown(void);
/* Called only after ordered validation; pure bounded copies under private lock. */
int broker_events_accept(const flood_hdr_t *h,const sensor_rec_t *record,void *context);
typedef struct {int scoid;rcvid_t rcvid;uint64_t now;const struct sigevent *event;} broker_event_context_t;
void broker_events_hint(int scoid,int level,uint64_t now);
int broker_events_disconnect(int scoid);
#endif
