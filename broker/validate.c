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
 /* Stage 4: hash received bytes verbatim, excluding the crc field. */
 uint32_t crc;
 const unsigned char *payload=(const unsigned char *)buffer+sizeof(*header);
 if(flood_message_crc(header,payload,header->len,&crc) || crc!=header->crc) return E_CRC;
 return 0;
}

#include "state.h"
#include <errno.h>
#include <stdlib.h>
int broker_tokens_load(broker_tokens_t *tokens) {
 static const char *const names[]={"FLOOD_TOKEN_SENSOR","FLOOD_TOKEN_ACTUATOR","FLOOD_TOKEN_TELEMETRY","FLOOD_TOKEN_HARNESS"};
 memset(tokens,0,sizeof(*tokens));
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
