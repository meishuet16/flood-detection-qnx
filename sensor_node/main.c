#include "app.h"

#include "p1_options.h"
#include "p1_anomaly.h"
#include "p1_cpa_sync.h"
#include "p1_cpb.h"
#include "p1_log.h"
#include "p1_runtime.h"
#include "ringbuf.h"
#include "shared_state.h"
#include "watchdog.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    const char *role;
    void *(*entry)(void *);
    int priority;
    pthread_t thread;
    int started;
} thread_spec_t;

static int parse_unsigned(const char *text, unsigned long maximum,
                          unsigned long *value)
{
    char *end;
    unsigned long parsed;

    if (text == NULL || *text == '\0' || *text == '-') {
        return -1;
    }
    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno != 0 || *end != '\0' || parsed > maximum) {
        return -1;
    }
    *value = parsed;
    return 0;
}

static int set_percentage(const char *text, unsigned *destination)
{
    unsigned long value;

    if (parse_unsigned(text, 100ul, &value) != 0) {
        return -1;
    }
    *destination = (unsigned)value;
    return 0;
}

static int copy_option_value(char *destination, size_t capacity,
                             const char *value)
{
    size_t length;

    if (value == NULL || *value == '\0') {
        return -1;
    }
    length = strlen(value);
    if (length >= capacity) {
        return -1;
    }
    memcpy(destination, value, length + 1u);
    return 0;
}

static int parse_arguments(int argc, char **argv, app_cfg_t *app,
                           p1_fault_rates_t *faults)
{
    int i;

    app->mode = MODE_RESOLUTION;
    app->duration_s = 60;
    app->seed = 42u;
    (void)strncpy(app->scenario, "normal", sizeof(app->scenario) - 1u);
    (void)strncpy(app->log_dir, "/tmp/flood_logs", sizeof(app->log_dir) - 1u);
    memset(faults, 0, sizeof(*faults));

    for (i = 1; i < argc; ++i) {
        const char *argument = argv[i];
        const char *value = strchr(argument, '=');
        size_t key_length = value == NULL ? strlen(argument)
                                          : (size_t)(value - argument);
        if (value != NULL) {
            ++value;
        }

        if (strncmp(argument, "--mode", key_length) == 0 &&
            key_length == sizeof("--mode") - 1u) {
            if (value == NULL) return -1;
            if (strcmp(value, "baseline") == 0) app->mode = MODE_BASELINE;
            else if (strcmp(value, "pi_only") == 0) app->mode = MODE_PI_ONLY;
            else if (strcmp(value, "resolution") == 0) app->mode = MODE_RESOLUTION;
            else return -1;
        } else if (strncmp(argument, "--duration", key_length) == 0 &&
                   key_length == sizeof("--duration") - 1u) {
            unsigned long parsed;
            if (value == NULL || parse_unsigned(value, (unsigned long)INT_MAX,
                                                 &parsed) != 0 || parsed == 0ul)
                return -1;
            app->duration_s = (int)parsed;
        } else if (strncmp(argument, "--seed", key_length) == 0 &&
                   key_length == sizeof("--seed") - 1u) {
            unsigned long parsed;
            if (value == NULL || parse_unsigned(value, UINT_MAX, &parsed) != 0)
                return -1;
            app->seed = (unsigned)parsed;
        } else if (strncmp(argument, "--scenario", key_length) == 0 &&
                   key_length == sizeof("--scenario") - 1u) {
            if (copy_option_value(app->scenario, sizeof(app->scenario), value) != 0)
                return -1;
        } else if (strncmp(argument, "--log", key_length) == 0 &&
                   key_length == sizeof("--log") - 1u) {
            if (copy_option_value(app->log_dir, sizeof(app->log_dir), value) != 0)
                return -1;
        } else if (strncmp(argument, "--fault-spike-pct", key_length) == 0 &&
                   key_length == sizeof("--fault-spike-pct") - 1u) {
            if (value == NULL || set_percentage(value, &faults->spike_pct) != 0)
                return -1;
        } else if (strncmp(argument, "--fault-missing-pct", key_length) == 0 &&
                   key_length == sizeof("--fault-missing-pct") - 1u) {
            if (value == NULL || set_percentage(value, &faults->missing_pct) != 0)
                return -1;
        } else if (strncmp(argument, "--fault-stuck-pct", key_length) == 0 &&
                   key_length == sizeof("--fault-stuck-pct") - 1u) {
            if (value == NULL || set_percentage(value, &faults->stuck_pct) != 0)
                return -1;
        } else if (strncmp(argument, "--fault-range-pct", key_length) == 0 &&
                   key_length == sizeof("--fault-range-pct") - 1u) {
            if (value == NULL || set_percentage(value, &faults->out_of_range_pct) != 0)
                return -1;
        } else {
            return -1;
        }
    }

    if (strcmp(app->scenario, "normal") != 0 &&
        strcmp(app->scenario, "flood_rise") != 0 &&
        strcmp(app->scenario, "flash") != 0 &&
        strcmp(app->scenario, "stall_sampler") != 0 &&
        strcmp(app->scenario, "cpa_controlled") != 0) {
        return -1;
    }
    return 0;
}

static int start_thread(thread_spec_t *spec, app_cfg_t *app)
{
    pthread_attr_t attributes;
    struct sched_param scheduling;
    int priority = spec->priority;
    int error;

#if defined(P1_TEST_STARTUP_PRIORITY_MISMATCH)
#if !defined(P1_TEST_PRIORITY_MISMATCH_ROLE)
#error "P1_TEST_PRIORITY_MISMATCH_ROLE must name the injected worker"
#endif
    if (strcmp(spec->role, P1_TEST_PRIORITY_MISMATCH_ROLE) == 0) {
        ++priority;
        fprintf(stderr,
                "TEST_INJECTION priority_mismatch role=%s configured=%d actual=%d\n",
                spec->role, spec->priority, priority);
    }
#endif

    error = pthread_attr_init(&attributes);
    if (error != 0) return error;
    error = pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = priority;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(&spec->thread, &attributes,
                                            spec->entry, app);
    (void)pthread_attr_destroy(&attributes);
    if (error == 0) spec->started = 1;
    return error;
}

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static int wait_for_startup_checks(unsigned int expected)
{
    const uint64_t timeout_ns = UINT64_C(1000000000);
    const struct timespec pause = {0, 1000000L};
    uint64_t start_ns = monotonic_ns();
    uint64_t deadline_ns;

    if (start_ns == 0u) return errno == 0 ? EIO : errno;
    deadline_ns = start_ns + timeout_ns;
    for (;;) {
        uint64_t now_ns;
        int runtime_error = p1_runtime_error();

        if (runtime_error != 0) return runtime_error;
        if (p1_runtime_startup_checks() >= expected) return 0;
        now_ns = monotonic_ns();
        if (now_ns == 0u) return errno == 0 ? EIO : errno;
        if (now_ns >= deadline_ns) return ETIMEDOUT;
        if (nanosleep(&pause, NULL) == -1 && errno != EINTR) return errno;
    }
}

static int handle_operator_input(void)
{
    static char line[32];
    static size_t used;
    char input[64];
    ssize_t count;
    size_t i;

    count = read(STDIN_FILENO, input, sizeof(input));
    if (count <= 0) return count == 0 ? 0 : -1;
    for (i = 0; i < (size_t)count; ++i) {
        if (input[i] == '\n' || input[i] == '\r') {
            line[used] = '\0';
            if (strcmp(line, "ack") == 0) shared_state_ack();
            used = 0u;
        } else if (used + 1u < sizeof(line)) {
            line[used++] = input[i];
        } else {
            used = 0u;
        }
    }
    return 1;
}

static int join_started_threads(thread_spec_t *threads, size_t count)
{
    size_t i;
    int first_error = 0;

    for (i = 0; i < count; ++i) {
        if (threads[i].started) {
            int error = pthread_join(threads[i].thread, NULL);
            if (error != 0) {
                fprintf(stderr, "THREAD_JOIN_FAIL role=%s error=%d\n",
                        threads[i].role, error);
                if (first_error == 0) first_error = error;
            }
        }
    }
    return first_error;
}

static void request_sampler_shutdown(void)
{
    int error = p1_runtime_request_shutdown();

    if (error < 0) p1_runtime_fail(-error);
}

static void close_anomaly_connection(void)
{
    int error = p1_anomaly_close();

    if (error < 0) p1_runtime_fail(-error);
}

static int shutdown_application(app_cfg_t *app, thread_spec_t *threads,
                                size_t thread_count, int cpa_initialized,
                                int log_initialized)
{
    int join_error;
    int cleanup_error = 0;
    int error;
    int runtime_error;
    uint64_t log_dropped;

    atomic_store_explicit(&app->stop, 1, memory_order_release);
    if (cpa_initialized) p1_cpa_sync_stop();
    request_sampler_shutdown();
    if (rb_signal_event() != 0) {
        error = errno == 0 ? EIO : errno;
        fprintf(stderr, "SHUTDOWN_FAIL ring_buffer error=%d\n", error);
        p1_runtime_fail(error);
        cleanup_error = error;
    }
    join_error = join_started_threads(threads, thread_count);
    close_anomaly_connection();

    if (cpa_initialized) {
        error = p1_cpa_sync_destroy();
        if (error != 0) {
            fprintf(stderr, "SHUTDOWN_FAIL cpa_sync error=%d\n", error);
            p1_runtime_fail(error);
            if (cleanup_error == 0) cleanup_error = error;
        }
    }
    if (log_initialized) {
        error = p1_log_shutdown();
        if (error != 0) {
            fprintf(stderr, "SHUTDOWN_FAIL logger error=%d\n", error);
            p1_runtime_fail(error);
            if (cleanup_error == 0) cleanup_error = error;
        }
    }
    log_dropped = p1_log_dropped();
    error = p1_runtime_destroy_channel();
    if (error != 0) {
        fprintf(stderr, "SHUTDOWN_FAIL channel cleanup error=%d\n", error);
        p1_runtime_fail(error < 0 ? -error : error);
        if (cleanup_error == 0) cleanup_error = error;
    }

    runtime_error = p1_runtime_error();
    if (runtime_error != 0) {
        fprintf(stderr, "RUNTIME_FAIL errno=%d\n", runtime_error);
    }
    if (join_error != 0 || cleanup_error != 0) return 1;
    fprintf(stderr, "SHUTDOWN_OK overwrites=%u log_dropped=%llu\n",
            rb_overwrites(), (unsigned long long)log_dropped);
    return runtime_error == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    app_cfg_t app;
    p1_fault_rates_t faults;
    thread_spec_t threads[6] = {
        {"sampler", sampler_thread, PRIO_SAMPLER, (pthread_t)0, 0},
        {"fusion", fusion_thread, PRIO_FUSION, (pthread_t)0, 0},
        {"uplink", uplink_thread, PRIO_UPLINK, (pthread_t)0, 0},
        {"actuator", actuator_thread, PRIO_ACTUATOR, (pthread_t)0, 0},
        {"watchdog", watchdog_thread, PRIO_WATCHDOG, (pthread_t)0, 0},
        {"cpa_test", cpa_test_thread, PRIO_CPA_TRIGGER, (pthread_t)0, 0}
    };
    size_t thread_count = 5u;
    size_t i;
    uint64_t deadline_ns;
    int stdin_open = 1;
    int error;
    int log_initialized = 0;
    int cpa_initialized = 0;

    memset(&app, 0, sizeof(app));
    if (parse_arguments(argc, argv, &app, &faults) != 0) {
        fprintf(stderr,
                "usage: sensor_node [--mode=baseline|pi_only|resolution] "
                "[--duration=seconds] [--seed=number] [--scenario=name] "
                "[--log=directory] [--fault-spike-pct=0..100] "
                "[--fault-missing-pct=0..100] [--fault-stuck-pct=0..100] "
                "[--fault-range-pct=0..100]\n");
        return 2;
    }
    atomic_init(&app.stop, 0);
    p1_options_set_fault_rates(&faults);
    if (strcmp(app.scenario, "cpa_controlled") == 0) thread_count = 6u;

    error = p1_runtime_create_channel();
    if (error != 0) {
        fprintf(stderr, "INIT_FAIL runtime_channel error=%d\n", error);
        return 1;
    }
    error = rb_init();
    if (error != 0) {
        fprintf(stderr, "INIT_FAIL ring_buffer error=%d\n", error);
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    error = shared_state_init(app.mode);
    if (error != 0) {
        fprintf(stderr, "INIT_FAIL shared_state error=%d\n", error);
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    wd_init();
    if (app.mode == MODE_BASELINE) p1_cpb_init();
    error = p1_log_init(app.log_dir);
    if (error != 0) {
        fprintf(stderr, "INIT_FAIL logger error=%d\n", error);
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    log_initialized = 1;
    if (strcmp(app.scenario, "cpa_controlled") == 0) {
        error = p1_cpa_sync_init();
        if (error != 0) {
            fprintf(stderr, "INIT_FAIL cpa_sync error=%d\n", error);
            (void)p1_log_shutdown();
            (void)p1_runtime_destroy_channel();
            return 1;
        }
        cpa_initialized = 1;
    }

    if (p1_runtime_error() != 0) {
        error = p1_runtime_error();
        goto shutdown;
    }
    if (log_initialized) {
        error = wait_for_startup_checks(1u);
        if (error != 0) {
            fprintf(stderr, "THREAD_START_CHECK_FAIL role=logger error=%d\n",
                    error);
            p1_runtime_fail(error);
            goto shutdown;
        }
    }

    for (i = 0; i < thread_count; ++i) {
        unsigned int expected_checks = p1_runtime_startup_checks() + 1u;

        if (p1_runtime_error() != 0) {
            error = p1_runtime_error();
            goto shutdown;
        }
        error = start_thread(&threads[i], &app);
        if (error != 0) {
            fprintf(stderr, "THREAD_CREATE_FAIL role=%s error=%d\n",
                    threads[i].role, error);
            p1_runtime_fail(error);
            goto shutdown;
        }
        error = wait_for_startup_checks(expected_checks);
        if (error != 0) {
            fprintf(stderr, "THREAD_START_CHECK_FAIL role=%s error=%d\n",
                    threads[i].role, error);
            p1_runtime_fail(error);
            goto shutdown;
        }
    }

    deadline_ns = monotonic_ns();
    if (deadline_ns == 0u) {
        p1_runtime_fail(errno == 0 ? EIO : errno);
        goto shutdown;
    }
    deadline_ns += (uint64_t)app.duration_s * UINT64_C(1000000000);
    for (;;) {
        uint64_t current_ns = monotonic_ns();
        struct pollfd descriptor;
        int timeout_ms = 100;
        int polled;

        if (p1_runtime_error() != 0) break;
        if (current_ns == 0u) {
            p1_runtime_fail(errno == 0 ? EIO : errno);
            break;
        }
        if (current_ns >= deadline_ns) break;
        descriptor.fd = STDIN_FILENO;
        descriptor.events = POLLIN;
        descriptor.revents = 0;
        polled = poll(stdin_open ? &descriptor : NULL,
                      stdin_open ? 1u : 0u, timeout_ms);
        if (polled < 0 && errno != EINTR) {
            p1_runtime_fail(errno);
            break;
        }
        if (polled > 0) {
            if (descriptor.revents & POLLIN) {
                if (handle_operator_input() <= 0) stdin_open = 0;
            }
            if (descriptor.revents & (POLLHUP | POLLERR | POLLNVAL)) {
                stdin_open = 0;
            }
        }
    }

shutdown:
    return shutdown_application(&app, threads, thread_count, cpa_initialized,
                                log_initialized);
}
