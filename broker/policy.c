#include "policy.h"
#include <errno.h>
#include <string.h>
int broker_policy_check(uint16_t source,uint16_t kind) {
 if(kind==MSG_ACTUATE) return E_POLICY;
 if(source==SRC_SENSOR && (kind==MSG_SENSOR || kind==MSG_ALERT || kind==MSG_HEARTBEAT)) return 0;
 if(source==SRC_TELEMETRY && (kind==MSG_TELEMETRY_REQ || kind==MSG_SUBSCRIBE)) return 0;
 return E_POLICY;
}
const char *broker_reject_reason(int status) {
 switch(status) {case 0:return "accepted";case E_VERSION:return "type_version";
 case E_LEN:return "length";case E_CRC:return "crc";case E_TOKEN:return "source_token";
 case E_REPLAY:return "sequence";case E_STALE:return "timestamp";case E_RANGE:return "sensor_value";
 case E_POLICY:return "policy";default:return "unsupported_or_transport";}
}
typedef struct {uint64_t now;size_t reply_capacity;broker_remaining_check_t accept;void *accept_context;} decision_t;
static int remaining(const flood_hdr_t *h,const sensor_rec_t *r,void *context) {
 decision_t *d=context;uint64_t now=d->now;
 int status=broker_validate_freshness(h,r,now);if(status) return status;
 status=broker_validate_ranges(h,r);if(status) return status;
 status=broker_policy_check(h->src_id,h->kind);if(status) return status;
 if(h->kind==MSG_TELEMETRY_REQ) return d->reply_capacity<sizeof(flood_telemetry_reply_t) ? EMSGSIZE:0;
 /* The ACL reserves ALERT and HEARTBEAT for SRC_SENSOR, but there is no
  * agreed wire payload or application meaning yet. Do not acknowledge or
  * advance replay state for messages that the application does not handle. */
 if(h->kind==MSG_ALERT || h->kind==MSG_HEARTBEAT) return ENOTSUP;
 if(h->kind!=MSG_SENSOR && h->kind!=MSG_SUBSCRIBE) return ENOTSUP;
 return d->accept ? d->accept(h,r,d->accept_context):h->kind==MSG_SUBSCRIBE ? ENOTSUP:0;
}
int broker_security_dispatch(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,
 size_t reply_capacity,flood_hdr_t *h,broker_state_view_t *view,broker_remaining_check_t accept,void *accept_context) {
 memset(h,0,sizeof(*h));
 int status=broker_validate_structure(buffer,capacity,copied,sent,h);
 if(!status) status=broker_validate_token(h,tokens);
 if(status) return broker_state_reject(state,status);
 sensor_rec_t record;const sensor_rec_t *p=NULL;
 if(h->kind==MSG_SENSOR) {memcpy(&record,(const unsigned char *)buffer+sizeof(*h),sizeof(record));p=&record;}
 decision_t d={now,reply_capacity,accept,accept_context};
 return broker_state_apply_snapshot(state,h,p,remaining,&d,view);
}

int broker_security_process(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,flood_hdr_t *h) {
 return broker_security_snapshot(state,tokens,buffer,capacity,copied,sent,now,0,h,NULL);
}

int broker_security_snapshot(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,
 size_t reply_capacity,flood_hdr_t *h,broker_state_view_t *view) {
 return broker_security_dispatch(state,tokens,buffer,capacity,copied,sent,now,reply_capacity,h,view,NULL,NULL);
}
