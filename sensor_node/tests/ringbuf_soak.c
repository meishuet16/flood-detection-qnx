#include "../ringbuf.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SOAK_SECONDS 600u
#define SAMPLE_PERIOD_NS UINT64_C(100000000)
#define EXPECTED_SAMPLES (SOAK_SECONDS * 10u)

static _Atomic int writer_done;
static _Atomic uint32_t published;
static _Atomic int reader_failed;
static _Atomic uint32_t consumed;
static _Atomic uint32_t skipped_total;

static uint64_t timespec_ns(const struct timespec *ts)
{
    return (uint64_t)ts->tv_sec * UINT64_C(1000000000) +
           (uint64_t)ts->tv_nsec;
}

static void add_ns(struct timespec *ts, uint64_t ns)
{
    ts->tv_sec += (time_t)(ns / UINT64_C(1000000000));
    ts->tv_nsec += (long)(ns % UINT64_C(1000000000));
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_nsec -= 1000000000L;
        ++ts->tv_sec;
    }
}

static void *producer(void *unused)
{
    struct timespec start;
    uint32_t seq;
    (void)unused;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        atomic_store(&reader_failed, 1);
        atomic_store(&writer_done, 1);
        return NULL;
    }
    for (seq = 1u; seq <= EXPECTED_SAMPLES; ++seq) {
        struct timespec release = start;
        struct timespec sampled_at;
        sensor_rec_t rec;
        int error;

        add_ns(&release, (uint64_t)seq * SAMPLE_PERIOD_NS);
        do {
            error = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME,
                                    &release, NULL);
        } while (error == EINTR);
        if (error != 0 || clock_gettime(CLOCK_MONOTONIC, &sampled_at) != 0) {
            atomic_store(&reader_failed, 1);
            break;
        }

        memset(&rec, 0, sizeof(rec));
        rec.seq = seq;
        rec.sample_ts_ns = timespec_ns(&sampled_at);
        rec.level_mm = (int32_t)seq;
        rec.rain_um_h = (int32_t)seq + 100;
        rec.flow_mlps = (int32_t)seq + 200;
        rb_push(&rec);
        atomic_store_explicit(&published, seq, memory_order_release);
    }
    atomic_store_explicit(&writer_done, 1, memory_order_release);
    return NULL;
}

static void *consumer(void *unused)
{
    uint32_t cursor = 0u;
    uint32_t previous = 0u;
    (void)unused;

    for (;;) {
        sensor_rec_t rec;
        uint32_t skipped = 0u;
        int result = rb_wait_next(&rec, &cursor, NULL, &skipped);

        if (result == 0) {
            if (rec.seq <= previous || rec.level_mm != (int32_t)rec.seq ||
                rec.rain_um_h != (int32_t)rec.seq + 100 ||
                rec.flow_mlps != (int32_t)rec.seq + 200) {
                atomic_store(&reader_failed, 1);
                break;
            }
            previous = rec.seq;
            atomic_fetch_add(&consumed, 1u);
            atomic_fetch_add(&skipped_total, skipped);
        } else if (result == 1) {
            if (atomic_load_explicit(&writer_done, memory_order_acquire) &&
                cursor >= atomic_load_explicit(&published, memory_order_acquire)) {
                break;
            }
        } else {
            atomic_store(&reader_failed, 1);
            break;
        }
    }
    return NULL;
}

int main(void)
{
    struct timespec start;
    struct timespec finish;
    pthread_t producer_id;
    pthread_t consumer_id;
    int error;

    if (rb_init() != 0 || clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        puts("FAIL ring buffer soak initialization");
        return 1;
    }
    error = pthread_create(&consumer_id, NULL, consumer, NULL);
    if (error != 0) {
        printf("FAIL create consumer: %d\n", error);
        return 1;
    }
    error = pthread_create(&producer_id, NULL, producer, NULL);
    if (error != 0) {
        atomic_store(&writer_done, 1);
        (void)pthread_join(consumer_id, NULL);
        printf("FAIL create producer: %d\n", error);
        return 1;
    }
    (void)pthread_join(producer_id, NULL);
    (void)pthread_join(consumer_id, NULL);
    if (clock_gettime(CLOCK_MONOTONIC, &finish) != 0) {
        puts("FAIL ring buffer soak timing");
        return 1;
    }

    printf("SOAK_SECONDS=%u PUBLISHED=%u CONSUMED=%u SKIPPED=%u "
           "OVERWRITES=%u ELAPSED_NS=%llu\n",
           SOAK_SECONDS,
           (unsigned)atomic_load(&published),
           (unsigned)atomic_load(&consumed),
           (unsigned)atomic_load(&skipped_total),
           (unsigned)rb_overwrites(),
           (unsigned long long)(timespec_ns(&finish) - timespec_ns(&start)));
    if (atomic_load(&reader_failed) ||
        atomic_load(&published) != EXPECTED_SAMPLES ||
        atomic_load(&consumed) + atomic_load(&skipped_total) != EXPECTED_SAMPLES) {
        puts("FAIL ring buffer sequence or snapshot integrity");
        return 1;
    }
    puts("PASS ring buffer 10-minute soak");
    return 0;
}
