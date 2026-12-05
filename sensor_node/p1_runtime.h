#ifndef SENSOR_NODE_P1_RUNTIME_H
#define SENSOR_NODE_P1_RUNTIME_H

#include <stdint.h>

int p1_runtime_create_channel(void);
int p1_runtime_channel_id(void);
int p1_runtime_connection_id(void);
int p1_runtime_request_shutdown(void);
int p1_runtime_destroy_channel(void);
int p1_thread_startup(const char *role, int expected_priority);
void p1_runtime_fail(int error);
int p1_runtime_error(void);

#endif
