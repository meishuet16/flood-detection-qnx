#include "../ringbuf.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

typedef struct {
    int failed;
} snapshot_check_t;

static sensor_rec_t make_record(uint32_t seq)
{
    sensor_rec_t rec;

    memset(&rec, 0, sizeof(rec));
    rec.seq = seq;
    rec.sample_ts_ns = (uint64_t)seq * UINT64_C(100000000);
    rec.level_mm = (int32_t)seq;
    rec.rain_um_h = (int32_t)seq + 100;
    rec.flow_mlps = (int32_t)seq + 200;
    return rec;
}

static void *writer_thread(void *argument)
{
    uint32_t seq;
    (void)argument;

    for (seq = 35u; seq < 1035u; ++seq) {
        sensor_rec_t rec = make_record(seq);
        rb_push(&rec);
    }
    return NULL;
}

static void *snapshot_reader_thread(void *argument)
{
    snapshot_check_t *check = argument;
    unsigned i;

    for (i = 0; i < 10000u; ++i) {
        sensor_rec_t rec;
        if (rb_latest(&rec) != 0 || rec.seq == 0u ||
            rec.sample_ts_ns != (uint64_t)rec.seq * UINT64_C(100000000) ||
            rec.level_mm != (int32_t)rec.seq ||
            rec.rain_um_h != (int32_t)rec.seq + 100 ||
            rec.flow_mlps != (int32_t)rec.seq + 200) {
            check->failed = 1;
            break;
        }
    }
    return NULL;
}

static void *signal_after_delay(void *unused)
{
    struct timespec delay = {0, 10000000L};
    (void)unused;
    (void)nanosleep(&delay, NULL);
    (void)rb_signal_event();
    return NULL;
}

static int test_init_empty_wrap_and_overwrite(void)
{
    sensor_rec_t rec;
    uint32_t seq;

    CHECK(rb_init() == 0);
    CHECK(rb_latest(&rec) == -1);
    for (seq = 1u; seq <= 34u; ++seq) {
        rec = make_record(seq);
        rb_push(&rec);
    }
    CHECK(rb_latest(&rec) == 0);
    CHECK(rec.seq == 34u);
    CHECK(rb_overwrites() == 2u);
    return 0;
}

static int test_next_reader_gets_oldest_retained_record_and_gap(void)
{
    sensor_rec_t rec;
    uint32_t last_seq = 0u;
    uint32_t skipped = 0u;
    _Atomic int stop = 0;

    CHECK(rb_wait_next(&rec, &last_seq, &stop, &skipped) == 0);
    CHECK(rec.seq == 3u);
    CHECK(last_seq == 3u);
    CHECK(skipped == 2u);
    skipped = 0u;
    CHECK(rb_wait_next(&rec, &last_seq, &stop, &skipped) == 0);
    CHECK(rec.seq == 4u);
    CHECK(skipped == 0u);
    return 0;
}

static int test_concurrent_reader_never_observes_a_torn_record(void)
{
    pthread_t writer;
    pthread_t reader;
    snapshot_check_t check = {0};

    CHECK(pthread_create(&reader, NULL, snapshot_reader_thread, &check) == 0);
    CHECK(pthread_create(&writer, NULL, writer_thread, NULL) == 0);
    CHECK(pthread_join(writer, NULL) == 0);
    CHECK(pthread_join(reader, NULL) == 0);
    CHECK(check.failed == 0);
    return 0;
}

static int test_event_wait_uses_condition_variable(void)
{
    pthread_t signaler;
    uint64_t generation = 0u;

    CHECK(pthread_create(&signaler, NULL, signal_after_delay, NULL) == 0);
    CHECK(rb_wait_event(&generation, NULL) == 0);
    CHECK(pthread_join(signaler, NULL) == 0);
    CHECK(generation == 1u);
    return 0;
}

int main(void)
{
    CHECK(test_init_empty_wrap_and_overwrite() == 0);
    CHECK(test_next_reader_gets_oldest_retained_record_and_gap() == 0);
    CHECK(test_concurrent_reader_never_observes_a_torn_record() == 0);
    CHECK(test_event_wait_uses_condition_variable() == 0);
    puts("PASS ring buffer tests");
    return 0;
}
