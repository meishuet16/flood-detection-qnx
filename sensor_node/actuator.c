/* Owner: P2. Hard real-time actuator (P2-03 .. P2-07).
 *
 * Highest SCHED_FIFO priority (30). Waits on the alarm_state condition
 * variable, copies the state, decides outside the lock and drives the
 * simulated pump / siren / gate. Latency = out_ts - sample_ts_ns of the
 * record that caused the change; > 20 ms is logged as DEADLINE_MISS.
 * CRITICAL never waits for the broker or the host (safety interlock). */

#include "app.h"
#include "shared_state.h"
#include "p1_log.h"
#include "p1_runtime.h"

#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <time.h>

typedef enum { PUMP_OFF = 0, PUMP_ON } pump_t;
typedef enum { SIREN_OFF = 0, SIREN_YELLOW, SIREN_RED } siren_t;
typedef enum { GATE_OPEN = 0, GATE_CLOSED } gate_t;

typedef struct {
    pump_t pump;
    siren_t siren;
    gate_t gate;
} outputs_t;

/* Execution time (wake -> output) histogram, 0.1 ms buckets up to 2 ms. */
#define WCET_BUCKETS 21

typedef struct {
    uint64_t count;
    uint64_t sum_ns;
    uint64_t max_ns;
    uint64_t hist[WCET_BUCKETS];
    uint64_t latency_count;
    uint64_t latency_max_ns;
    uint64_t misses;
} actuator_stats_t;

static uint64_t now_ns(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static const char *risk_name(uint8_t risk)
{
    static const char *const names[] = {"NORMAL", "ADVISORY", "WARNING",
                                        "CRITICAL", "DEGRADED"};
    return risk <= RISK_DEGRADED ? names[risk] : "?";
}

/* Fail safe: DEGRADED (from fusion or watchdog) holds at least WARNING. */
static outputs_t decide(const alarm_state_t *s)
{
    outputs_t out = {PUMP_OFF, SIREN_OFF, GATE_OPEN};
    uint8_t risk = s->risk;

    if (risk == RISK_DEGRADED || (s->degraded && risk < RISK_WARNING)) {
        risk = RISK_WARNING;
    }
    if (risk == RISK_CRITICAL) {
        out.pump = PUMP_ON;
        out.siren = SIREN_RED;
        out.gate = GATE_CLOSED;
    } else if (risk == RISK_WARNING) {
        out.siren = SIREN_YELLOW;
    }
    return out;
}

/* The "hardware write": in SIL this is a store to the simulated outputs. */
static volatile outputs_t simulated_io;

static void apply(const outputs_t *out)
{
    simulated_io = *out;
}

static void show(const alarm_state_t *s, const outputs_t *out,
                 int64_t latency_ns)
{
    static const char *const colour[] = {"\033[32m", "\033[33m", "\033[31m"};
    static const char *const siren[] = {"OFF", "YELLOW", "RED"};

    fprintf(stderr,
            "%sACTUATOR risk=%s%s%s pump=%s siren=%s gate=%s seq=%u latency_ms=%.3f\033[0m\n",
            colour[out->siren], risk_name(s->risk),
            s->degraded ? "+WD_DEGRADED" : "", s->acked ? "+ACKED" : "",
            out->pump == PUMP_ON ? "ON" : "OFF", siren[out->siren],
            out->gate == GATE_CLOSED ? "CLOSED" : "OPEN", s->seq,
            latency_ns < 0 ? -1.0 : (double)latency_ns / 1e6);
}

static void record_exec(actuator_stats_t *st, uint64_t exec_ns)
{
    uint64_t bucket = exec_ns / 100000u;

    ++st->count;
    st->sum_ns += exec_ns;
    if (exec_ns > st->max_ns) st->max_ns = exec_ns;
    if (bucket >= WCET_BUCKETS) bucket = WCET_BUCKETS - 1u;
    ++st->hist[bucket];
}

static void print_summary(const actuator_stats_t *st)
{
    char line[256];
    size_t used = 0u;
    int i;

    fprintf(stderr,
            "ACTUATOR_SUMMARY events=%llu exec_mean_ns=%llu exec_max_ns=%llu "
            "budget_ns=2000000 latency_events=%llu latency_max_ns=%llu "
            "deadline_misses=%llu\n",
            (unsigned long long)st->count,
            (unsigned long long)(st->count ? st->sum_ns / st->count : 0u),
            (unsigned long long)st->max_ns,
            (unsigned long long)st->latency_count,
            (unsigned long long)st->latency_max_ns,
            (unsigned long long)st->misses);
    for (i = 0; i < WCET_BUCKETS && used < sizeof(line); ++i) {
        int n = snprintf(line + used, sizeof(line) - used, "%s%llu",
                         i ? "," : "", (unsigned long long)st->hist[i]);
        if (n < 0) break;
        used += (size_t)n;
    }
    fprintf(stderr, "ACTUATOR_EXEC_HIST_0.1ms %s\n", line);
    p1_log_emit("actuator", "WCET", 0u, (int64_t)st->max_ns,
                (int64_t)(st->count ? st->sum_ns / st->count : 0u),
                "exec max ns, mean ns");
}

void *actuator_thread(void *arg)
{
    app_cfg_t *app = (app_cfg_t *)arg;
    actuator_stats_t stats;
    alarm_state_t state;
    outputs_t current = {PUMP_OFF, SIREN_OFF, GATE_OPEN};
    uint32_t last_ver = 0u;
    uint64_t last_sample_ts = 0u;
    double ns_per_cycle;

    if (app == NULL || p1_thread_startup("actuator", PRIO_ACTUATOR) != 0) {
        return NULL;
    }
    memset(&stats, 0, sizeof(stats));
    ns_per_cycle = 1e9 / (double)SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    apply(&current);

    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        uint64_t wake_ts;
        uint64_t out_ts;
        uint64_t c0;
        uint64_t exec_ns;
        int64_t latency_ns = -1;
        outputs_t next;
        int changed;

        shared_state_wait(&state, last_ver);
        if (state.version == last_ver) continue; /* timeout: check stop */
        c0 = ClockCycles();
        wake_ts = now_ns();
        last_ver = state.version;

        next = decide(&state);
        changed = memcmp(&next, &current, sizeof(next)) != 0;
        if (changed) apply(&next);
        out_ts = now_ns();
        exec_ns = (uint64_t)((double)(ClockCycles() - c0) * ns_per_cycle);
        current = next;
        record_exec(&stats, exec_ns);

        /* DEGRADED means "no valid data for > 500 ms" (file 01 §1.3), so its
           cause record is the LAST GOOD sample and is >= 500 ms old by
           definition. Sample->output latency is meaningless here and is not
           a 20 ms deadline event; log the data age separately instead. The
           fail-safe reaction time is HB_MISS / STATE -> OUTPUT. */
        if (state.risk == RISK_DEGRADED) {
            if (state.sample_ts_ns != 0u && state.sample_ts_ns != last_sample_ts) {
                last_sample_ts = state.sample_ts_ns;
                p1_log_emit_at("actuator", "DEGRADED_OUT", out_ts, state.seq,
                               (int64_t)(out_ts - state.sample_ts_ns),
                               (int64_t)STALE_NS,
                               "data_age_ns, not a deadline event");
            }
        } else if (state.sample_ts_ns != 0u &&
                   state.sample_ts_ns != last_sample_ts) {
            /* Latency only for a new cause record (ack / watchdog-only
               changes reuse the old sample timestamp). */
            last_sample_ts = state.sample_ts_ns;
            latency_ns = (int64_t)(out_ts - state.sample_ts_ns);
            ++stats.latency_count;
            if ((uint64_t)latency_ns > stats.latency_max_ns) {
                stats.latency_max_ns = (uint64_t)latency_ns;
            }
        }

        /* Logging happens after the output, outside every lock. */
        p1_log_emit_at("actuator", "ACT_WAKE", wake_ts, state.seq, state.risk,
                       (int64_t)state.version, "wake");
        p1_log_emit_at("actuator", "OUTPUT", out_ts, state.seq, state.risk,
                       latency_ns, "latency_ns");
        p1_log_emit_at("actuator", "EXEC", out_ts, state.seq,
                       (int64_t)exec_ns, (int64_t)(current.siren),
                       "exec_ns, siren");
        if (latency_ns > (int64_t)DEADLINE_ACT_NS) {
            ++stats.misses;
            p1_log_emit_at("actuator", "DEADLINE_MISS", out_ts, state.seq,
                           latency_ns, (int64_t)DEADLINE_ACT_NS, "latency_ns");
        }
        if (changed || latency_ns > (int64_t)DEADLINE_ACT_NS) {
            show(&state, &current, latency_ns);
        }
    }

    print_summary(&stats);
    return NULL;
}
