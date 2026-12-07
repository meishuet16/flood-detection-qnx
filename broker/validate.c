#include "validate.h"
#include "crc32.h"
#include <string.h>
int broker_validate_structure(const void *buffer,size_t capacity,
                              ssize_t copied,ssize_t sent,flood_hdr_t *header) {
 /* Stage 1: enough actually available bytes for a header. */
 if(!buffer || !header || capacity<sizeof(*header) || copied<(ssize_t)sizeof(*header) || sent<(ssize_t)sizeof(*header)) return E_LEN;
 memcpy(header,buffer,sizeof(*header));
 /* Stage 2 precedes even a declared-length mismatch. */
 if(header->type!=FLOOD_MSG_TYPE || header->version!=FLOOD_VERSION) return E_VERSION;
 /* Stage 3: subtract only after signed lengths are known nonnegative. No
  * potentially overflowing addition of untrusted declared payload length. */
 if(copied!=sent || (size_t)copied>capacity || (size_t)sent-sizeof(*header)!=header->len) return E_LEN;
 if(header->kind==MSG_SENSOR && header->len!=sizeof(sensor_rec_t)) return E_LEN;
 if(header->kind==MSG_TELEMETRY_REQ && header->len) return E_LEN;
 if(header->kind==MSG_SUBSCRIBE && header->len!=sizeof(struct sigevent)) return E_LEN;
 /* Stage 4: hash received bytes verbatim, excluding the crc field. */
 uint32_t crc;
 const unsigned char *payload=(const unsigned char *)buffer+sizeof(*header);
 if(flood_message_crc(header,payload,header->len,&crc) || crc!=header->crc) return E_CRC;
 return 0;
}

#include "state.h"
#include "flood_cfg.h"
#include <errno.h>
#include <stdlib.h>
int broker_tokens_load(broker_tokens_t *tokens) {
 static const char *const names[]={"FLOOD_TOKEN_SENSOR","FLOOD_TOKEN_ACTUATOR","FLOOD_TOKEN_TELEMETRY","FLOOD_TOKEN_HARNESS"};
 memset(tokens,0,sizeof(*tokens));
#ifdef FLOOD_TOKEN_SENSOR
 tokens->value[0]=(uint32_t)FLOOD_TOKEN_SENSOR;
#endif
#ifdef FLOOD_TOKEN_ACTUATOR
 tokens->value[1]=(uint32_t)FLOOD_TOKEN_ACTUATOR;
#endif
#ifdef FLOOD_TOKEN_TELEMETRY
 tokens->value[2]=(uint32_t)FLOOD_TOKEN_TELEMETRY;
#endif
#ifdef FLOOD_TOKEN_HARNESS
 tokens->value[3]=(uint32_t)FLOOD_TOKEN_HARNESS;
#endif
 for(unsigned i=0;i<4;++i) {
  const char *text=getenv(names[i]);if(!text) continue;
  char *end;errno=0;unsigned long value=strtoul(text,&end,0);
  if(!*text || *text=='-' || *end || errno || !value || value>UINT32_MAX) return EINVAL;
  tokens->value[i]=(uint32_t)value;
 }
 return 0;
}
int broker_validate_token(const flood_hdr_t *h,const broker_tokens_t *tokens) {
 int slot=broker_source_index(h->src_id);
 return slot<0 || !tokens->value[slot] || h->token!=tokens->value[slot] ? E_TOKEN:0;
}

#include "flood_cfg.h"
static int stale(uint64_t timestamp,uint64_t now) {
 return !timestamp || timestamp>now || now-timestamp>STALE_NS;
}
int broker_validate_freshness(const flood_hdr_t *h,const sensor_rec_t *r,uint64_t now) {
 if(stale(h->ts_ns,now)) return E_STALE;
 if(h->kind==MSG_SENSOR && (!r || stale(r->sample_ts_ns,now) || r->sample_ts_ns>h->ts_ns)) return E_STALE;
 return 0;
}
int broker_validate_ranges(const flood_hdr_t *h,const sensor_rec_t *r) {
 if(h->kind!=MSG_SENSOR) return 0;
 if(!r || h->seq!=r->seq || r->level_mm<0 || r->level_mm>LVL_MAX_MM || r->risk>4 || (r->quality & ~0x0fu)) return E_RANGE;
 /* Known fault flags are telemetry, not permission to bypass numeric checks.
  * No extra rain/flow/temp/humidity physical ranges are frozen in the pack. */
 return 0;
}
