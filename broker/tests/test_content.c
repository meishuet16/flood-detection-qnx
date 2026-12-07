#include "validate.h"
#include "flood_cfg.h"
#include "rt_util.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 uint64_t now=1000000000ULL;flood_hdr_t h={.kind=MSG_SENSOR,.seq=7,.ts_ns=now};
 sensor_rec_t r={.seq=7,.sample_ts_ns=now,.level_mm=0};
 assert(broker_validate_freshness(&h,&r,now)==0);
 h.ts_ns=now-STALE_NS;r.sample_ts_ns=h.ts_ns;assert(broker_validate_freshness(&h,&r,now)==0);
 --h.ts_ns;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 h.ts_ns=now;r.sample_ts_ns=now-STALE_NS;assert(broker_validate_freshness(&h,&r,now)==0);
 --r.sample_ts_ns;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 r.sample_ts_ns=now;h.ts_ns=UINT64_MAX;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 h.ts_ns=now;r.sample_ts_ns=UINT64_MAX;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 r.sample_ts_ns=0;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 r.sample_ts_ns=now;h.ts_ns=0;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 h.ts_ns=now-1;assert(broker_validate_freshness(&h,&r,now)==E_STALE);
 assert(rt_now_ns(&now)==0);h.ts_ns=now;r.sample_ts_ns=now;assert(broker_validate_freshness(&h,&r,now)==0);
 assert(broker_validate_ranges(&h,&r)==0);r.level_mm=LVL_MAX_MM;assert(broker_validate_ranges(&h,&r)==0);
 r.level_mm=-1;assert(broker_validate_ranges(&h,&r)==E_RANGE);
 r.level_mm=11000;r.quality=2;assert(broker_validate_ranges(&h,&r)==E_RANGE);r.level_mm=1000;
 for(unsigned q=0;q<16;++q) {r.quality=(uint16_t)q;assert(broker_validate_ranges(&h,&r)==0);}
 r.quality=16;assert(broker_validate_ranges(&h,&r)==E_RANGE);r.quality=0;
 for(unsigned risk=0;risk<=4;++risk) {r.risk=(uint8_t)risk;assert(broker_validate_ranges(&h,&r)==0);}
 r.risk=5;assert(broker_validate_ranges(&h,&r)==E_RANGE);r.risk=0;
 r.seq=8;assert(broker_validate_ranges(&h,&r)==E_RANGE);r.seq=7;
 r.temp_dc=-32768;r.hum_dpct=65535;r.rain_um_h=-1;r.flow_mlps=-1;
 assert(broker_validate_ranges(&h,&r)==0);
 puts("PASS monotonic freshness boundaries, zero/future/overflow timestamps, distinct sample/send timestamps, water/risk/quality ranges and immutable sequence match");return 0;
}
