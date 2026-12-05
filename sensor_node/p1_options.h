#ifndef SENSOR_NODE_P1_OPTIONS_H
#define SENSOR_NODE_P1_OPTIONS_H

#include "p1_sensor_logic.h"

void p1_options_set_fault_rates(const p1_fault_rates_t *rates);
p1_fault_rates_t p1_options_get_fault_rates(void);

#endif
