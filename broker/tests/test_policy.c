#include "policy.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 const uint16_t sources[]={SRC_SENSOR,SRC_ACTUATOR,SRC_TELEMETRY,SRC_HARNESS,99};
 for(unsigned i=0;i<5;++i) for(uint16_t kind=1;kind<=7;++kind) {
  int allowed=(sources[i]==SRC_SENSOR && kind<=3) || (sources[i]==SRC_TELEMETRY && (kind==4 || kind==5));
  assert(broker_policy_check(sources[i],kind)==(allowed ? 0:E_POLICY));
 }
 puts("PASS exact policy table, no extra source privileges and unconditional ACTUATE rejection");return 0;
}
