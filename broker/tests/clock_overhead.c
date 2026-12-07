#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define BATCHES 500u
#define READS_PER_BATCH 512u

static volatile uint64_t sink;

static uint64_t cpu_now_ns(void)
{
    struct timespec value;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value) == -1) {
        perror("clock_gettime(CLOCK_THREAD_CPUTIME_ID)");
        exit(1);
    }
    return (uint64_t)value.tv_sec * 1000000000ULL +
        (uint64_t)value.tv_nsec;
}

static int compare_double(const void *left, const void *right)
{
    double a = *(const double *)left;
    double b = *(const double *)right;
    return (a > b) - (a < b);
}

static double percentile(const double *sorted, size_t count,
                         unsigned numerator, unsigned denominator)
{
    size_t index = (count * numerator + denominator - 1u) / denominator;
    if (index == 0u) index = 1u;
    return sorted[index - 1u];
}

int main(void)
{
    double observed[BATCHES];
    double controls[BATCHES];
    uint64_t total_observed = 0u;
    uint64_t total_control = 0u;
    for (unsigned batch = 0; batch < BATCHES; ++batch) {
        struct timespec sample;
        uint64_t sum = 0u;
        uint64_t start = cpu_now_ns();
        for (unsigned i = 0; i < READS_PER_BATCH; ++i) {
            if (clock_gettime(CLOCK_MONOTONIC, &sample) == -1) {
                perror("clock_gettime(CLOCK_MONOTONIC)");
                return 1;
            }
            sum += (uint64_t)sample.tv_nsec;
        }
        uint64_t with_reads = cpu_now_ns() - start;
        sink ^= sum;

        start = cpu_now_ns();
        sum = 0u;
        for (unsigned i = 0; i < READS_PER_BATCH; ++i) {
            sum += (uint64_t)i;
        }
        uint64_t control = cpu_now_ns() - start;
        sink ^= sum;
        observed[batch] = (double)with_reads / (double)READS_PER_BATCH;
        controls[batch] = (double)control / (double)READS_PER_BATCH;
        total_observed += with_reads;
        total_control += control;
    }

    qsort(observed, BATCHES, sizeof(observed[0]), compare_double);
    qsort(controls, BATCHES, sizeof(controls[0]), compare_double);
    double mean = 0.0;
    for (unsigned i = 0; i < BATCHES; ++i) mean += observed[i];
    mean /= (double)BATCHES;
    double control_mean = 0.0;
    for (unsigned i = 0; i < BATCHES; ++i) control_mean += controls[i];
    control_mean /= (double)BATCHES;
    double incremental = ((double)total_observed - (double)total_control) /
        (double)(BATCHES * READS_PER_BATCH);
    printf("CLOCK_SUMMARY calls=%u batches=%u reads_per_batch=%u "
           "monotonic_cpu_ns_per_call raw_min=%.3f raw_mean=%.3f "
           "raw_p95=%.3f raw_p99=%.3f raw_max=%.3f control_mean=%.3f "
           "estimated_incremental_mean=%.3f sink=%llu\n",
           BATCHES * READS_PER_BATCH, BATCHES, READS_PER_BATCH,
           observed[0], mean, percentile(observed, BATCHES, 95u, 100u),
           percentile(observed, BATCHES, 99u, 100u),
           observed[BATCHES - 1u], control_mean, incremental,
           (unsigned long long)sink);
    return 0;
}
