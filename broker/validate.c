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
