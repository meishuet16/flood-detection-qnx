#include "flood_cfg.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
 assert(PRIO_ACTUATOR==30);
 assert(PRIO_FUSION==28);
 assert(PRIO_BROKER==25);
 assert(PRIO_WATCHDOG==24);
 assert(PRIO_CPA_TRIGGER==29);
 assert(PRIO_HOG==22);
 assert(PRIO_SAMPLER==20);
 assert(PRIO_UPLINK==15);
 assert(PRIO_TELEMETRY==10);
 assert(PERIOD_SAMPLER_NS==100000000ULL);
 assert(PERIOD_WATCHDOG_NS==250000000ULL);
 assert(PERIOD_TELEM_NS==1000000000ULL);
 assert(DEADLINE_ACT_NS==20000000ULL);
 assert(strcmp(HOST_UDP_IP_DEFAULT,"192.168.56.1")==0);
 assert(HOST_UDP_PORT_DEFAULT==5005);
 assert(LVL_ADVISORY_MM==1500);
 assert(LVL_WARNING_MM==2000);
 assert(LVL_WARNING_RAIN_MM==1700);
 assert(LVL_CRITICAL_MM==2500);
 assert(LVL_CRIT_CLEAR_MM==2300);
 assert(LVL_MAX_MM==10000);
 assert(JUMP_CONFIRM_MM==500);
 assert(STALE_NS==500000000ULL);
 assert(CPA_TRIAL_PERIOD_NS==500000000ULL);
 assert(CPA_LOCK_HOLD_NS==40000000ULL);
 assert(CPA_HOG_BUSY_NS==60000000ULL);
 assert(CPA_TRIGGER_DELAY_NS==2000000ULL);
 assert(CPU_RUNMASK==0x1);
 assert(MODE_BASELINE==0 && MODE_PI_ONLY==1 && MODE_RESOLUTION==2);
 puts("PASS all 28 section-3.3 constants and run_mode_t");return 0;
}
