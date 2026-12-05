#include "p1_options.h"

static p1_fault_rates_t configured_fault_rates;

void p1_options_set_fault_rates(const p1_fault_rates_t *rates)
{
    if (rates != 0) {
        configured_fault_rates = *rates;
    }
}

p1_fault_rates_t p1_options_get_fault_rates(void)
{
    return configured_fault_rates;
}
