#include "events.h"

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

static int fail_next;

int tlog_emit(const char *module, const char *event, uint32_t seq,
              int64_t value1, int64_t value2, const char *note)
{
    (void)module;
    (void)event;
    (void)seq;
    (void)value1;
    (void)value2;
    (void)note;
    if (fail_next) {
        fail_next = 0;
        return EAGAIN;
    }
    return 0;
}

int main(void)
{
    assert(broker_events_init() == 0);
    assert(broker_events_log_drops() == 0u);
    broker_events_test_emit_log();
    assert(broker_events_log_drops() == 0u);
    fail_next = 1;
    broker_events_test_emit_log();
    assert(broker_events_log_drops() == 1u);
    fail_next = 1;
    broker_events_test_emit_log();
    assert(broker_events_log_drops() == 2u);
    broker_events_test_emit_log();
    assert(broker_events_log_drops() == 2u);
    assert(broker_events_shutdown() == 0);
    puts("PASS event logger failures increment only the event drop counter");
    return 0;
}
