#include "crc32.h"
#include "p1_uplink_adapter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
 assert(flood_crc32("123456789",9)==0xcbf43926u);
 assert(flood_crc32(NULL,0)==0);
 sensor_rec_t rec={0}; rec.seq=17; rec.sample_ts_ns=100; rec.level_mm=2345;
 flood_sensor_msg_t m; uint32_t c, original;
 assert(p1_uplink_build_message(&rec,3,200,&m)==0);
 assert(m.rec.seq==17 && m.rec.sample_ts_ns==100 && m.rec.pad==0);
 assert(flood_message_crc(&m.h,&m.rec,sizeof(m.rec),&c)==0 && c==m.h.crc);
 original=c; m.h.crc^=1;
 assert(flood_message_crc(&m.h,&m.rec,sizeof(m.rec),&c)==0 && c==original);
 unsigned char *h=(unsigned char *)&m.h;
 for(size_t i=0;i<offsetof(flood_hdr_t,crc);++i) {
  h[i]^=1; uint32_t got=flood_crc32_update(0xffffffffu,h,offsetof(flood_hdr_t,crc));
  got=flood_crc32_update(got,&m.rec,sizeof(m.rec))^0xffffffffu;
  assert(got!=original); h[i]^=1;
 }
 unsigned char *p=(unsigned char *)&m.rec;
 for(size_t i=0;i<sizeof(m.rec);++i) {
  p[i]^=1; assert(flood_message_crc(&m.h,&m.rec,sizeof(m.rec),&c)==0 && c!=original); p[i]^=1;
 }
 assert(flood_message_crc(&m.h,NULL,1,&c)<0);
 assert(flood_message_crc(NULL,NULL,0,&c)<0);
 puts("PASS CRC vector, all covered bytes, excluded crc, P1 adapter compatibility"); return 0;
}
