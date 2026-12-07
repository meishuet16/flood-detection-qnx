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
static int remaining(const flood_hdr_t *h,const sensor_rec_t *r,void *context) {
 uint64_t now=*(uint64_t *)context;
 int status=broker_validate_freshness(h,r,now);if(status) return status;
 status=broker_validate_ranges(h,r);if(status) return status;
 status=broker_policy_check(h->src_id,h->kind);if(status) return status;
 return h->kind==MSG_SENSOR ? 0:ENOTSUP;
}
int broker_security_process(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,
 flood_hdr_t *h) {
 memset(h,0,sizeof(*h));
 int status=broker_validate_structure(buffer,capacity,copied,sent,h);
 if(!status) status=broker_validate_token(h,tokens);
 if(status) return broker_state_reject(state,status);
 sensor_rec_t record;const sensor_rec_t *p=NULL;
 if(h->kind==MSG_SENSOR) {memcpy(&record,(const unsigned char *)buffer+sizeof(*h),sizeof(record));p=&record;}
 return broker_state_apply(state,h,p,remaining,&now);
}
