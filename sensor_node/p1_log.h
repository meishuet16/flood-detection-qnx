#ifndef SENSOR_NODE_P1_LOG_H
#define SENSOR_NODE_P1_LOG_H

#include <stdint.h>

int p1_log_init(const char *directory);
void p1_log_emit(const char *thread, const char *event, uint32_t seq,
                 int64_t value1, int64_t value2, const char *note);
void p1_log_emit_at(const char *thread, const char *event, uint64_t ts_ns,
                    uint32_t seq, int64_t value1, int64_t value2,
                    const char *note);
int p1_log_shutdown(void);
uint64_t p1_log_dropped(void);

#endif
