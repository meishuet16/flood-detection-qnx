#ifndef SENSOR_NODE_APP_H
#define SENSOR_NODE_APP_H

#include <stdatomic.h>

#include "flood_cfg.h"

typedef struct {
    run_mode_t mode;
    int duration_s;
    unsigned seed;
    char scenario[32];
    char log_dir[128];
    _Atomic int stop;
} app_cfg_t;

void *sampler_thread(void *app);
void *fusion_thread(void *app);
void *uplink_thread(void *app);
void *actuator_thread(void *app);
void *watchdog_thread(void *app);
void *cpa_test_thread(void *app);

#endif
