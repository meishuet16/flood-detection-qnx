#if HEADER_ORDER == 1
#include "flood_cfg.h"
#elif HEADER_ORDER == 2
#include "flood_msg.h"
#elif HEADER_ORDER == 3
#include "flood_cfg.h"
#include "flood_msg.h"
#elif HEADER_ORDER == 4
#include "flood_msg.h"
#include "flood_cfg.h"
#else
#error "HEADER_ORDER must be 1..4"
#endif
#include <stdio.h>
_Static_assert(PULSE_TIMER==_PULSE_CODE_MINAVAIL,"timer pulse");
_Static_assert(PULSE_ANOMALY==_PULSE_CODE_MINAVAIL+1,"anomaly pulse");
_Static_assert(PULSE_TELEM_READY==_PULSE_CODE_MINAVAIL+2,"telemetry pulse");
_Static_assert(PULSE_SHUTDOWN==_PULSE_CODE_MINAVAIL+3,"shutdown pulse");
_Static_assert(PULSE_ANOMALY_SEQ==_PULSE_CODE_MINAVAIL+4,"sequence anomaly pulse");
int main(void) {printf("PASS independent/header order %d pulse definitions\n",HEADER_ORDER);return 0;}
