#include "crc32.h"
#include <errno.h>
uint32_t flood_crc32_update(uint32_t state, const void *data, size_t len) {
 const unsigned char *p=data;
 for (size_t i=0;i<len;++i) {
  state ^= p[i];
  for (unsigned b=0;b<8;++b) state=(state>>1)^(0xedb88320u & (0u-(state&1u)));
 }
 return state;
}
uint32_t flood_crc32(const void *data, size_t len) {
 return flood_crc32_update(0xffffffffu,data,len)^0xffffffffu;
}
int flood_message_crc(const flood_hdr_t *h,const void *payload,size_t len,uint32_t *out) {
 if (!h || !out || (!payload && len) || len!=h->len) return -EINVAL;
 uint32_t c=flood_crc32_update(0xffffffffu,h,offsetof(flood_hdr_t,crc));
 *out=flood_crc32_update(c,payload,len)^0xffffffffu;
 return 0;
}
