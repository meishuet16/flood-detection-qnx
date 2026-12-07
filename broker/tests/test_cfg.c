#include "flood_cfg.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 assert(MODE_BASELINE==0 && MODE_PI_ONLY==1 && MODE_RESOLUTION==2);
 assert(PRIO_ACTUATOR==30 && PRIO_BROKER==25 && PRIO_SAMPLER==20);
 assert(PERIOD_SAMPLER_NS==100000000ULL && STALE_NS==500000000ULL);
 assert(CPU_RUNMASK==1 && CPA_TRIGGER_DELAY_NS==2000000ULL);
 puts("PASS configuration"); return 0;
}
