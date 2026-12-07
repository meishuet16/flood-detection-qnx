# Common v1 handoff — Phase 1

## Delivered scope

Frozen section-3.2 QNX x86_64 message layouts, reject codes and pulses; section-3.3 priorities/periods/thresholds/modes; reflected CRC-32/ISO-HDLC; real-time helpers; asynchronous CSV logger; independent tests and top-level build targets. No broker server is implemented in this phase.

All struct sizes and every field offset are asserted at compile time: header 32, sensor record 32, sensor message 64 and reply 8 bytes. sensor_rec_t begins sample_ts_ns then seq exactly as frozen. Never copy the Phase 0 mock layout into production. Preserve rec.seq and rec.sample_ts_ns throughout processing.

## APIs and compatibility

- crc32.h: flood_crc32_update is an incremental raw CRC state; flood_crc32 is init/xorout 0xffffffff; flood_message_crc checks pointers/length and hashes header bytes 0..27 followed by the exact payload bytes. The crc field itself is excluded. All native wire objects must be initialized fully, including explicit pad. The x86_64 asserted layouts have no implicit uncovered holes. Received CRC must be computed on received bytes without normalizing or clearing malicious values. Never hash the enclosing message including its crc field. P1's current adapter matched the implementation on QNX; it remains unchanged.
- rt_util.h: functions return zero or negative errno. rt_now_ns reads CLOCK_MONOTONIC; rt_set_sched/get_sched manage the current thread; rt_pin_cpu sets its runmask; rt_print_self verifies policy/priority; rt_periodic_pulse uses explicit pulse priority (not inherited process startup priority), and the caller owns deletion before detaching connections. API calls must happen outside application locks.
- tlog.h: one singleton logger per process. Main serializes init/shutdown, creates the output directory first and joins producers before shutdown. A bounded 256-row queue drops new rows with -ENOBUFS and counts drops. Strings over the documented bounds fail -EMSGSIZE, never truncate silently. Writer runs FIFO priority 1 and flushes batches of up to 32. It drains and flushes at shutdown. Check return codes and io_error; accepted means queued, while written counts serialized rows (check io_error for flush/close failure). Module CSV is overwritten on initialization; use distinct run directories. Internal synchronization failures fail fast. No producer performs file I/O, and callers must never invoke logging while holding application-state locks. Trace IDs 100..115 correspond to the fixed required events in requirement order; 116 is for additional events. trace_errors records kernel insertion failures. Successful insertion is not proof of a captured .kev trace.

## Member-side integration recommendations (not applied here)

| Owner / file / function | Recommendation |
|---|---|
| P1 p1_uplink_adapter.c / p1_uplink_build_message | Can later call shared CRC after group review; preserve initialization, sequence and sample timestamp behavior. No change is necessary merely to obtain identical CRC bytes. |
| P1 p1_uplink_adapter.h / P1_SENSOR_TOKEN_VALUE | Makefile maps from FLOOD_TOKEN_SENSOR for production. Historical fake-broker token is not approved. See P3_TOKEN_CONFIGURATION.md. |
| P1 p1_runtime.c / p1_thread_startup | Later map runmask to rt_pin_cpu and self-check to rt_print_self, but convert negative errno to P1's positive runtime_error convention and preserve p1_runtime_fail behavior. Keep explicit sampler pulse priority in sampler.c. |
| P1 p1_log.c/.h and main.c lifecycle | Later map emit/emit_at to tlog with the identical CSV fields and original logical timestamps. Preserve low-priority writer and drop reporting; avoid running two writers against the same file. P1's existing API remains untouched. |
| P2 sources on p2-actuator | Integrate shared_state, actuator, watchdog and cpa_test through team review. They are not on this branch. flood_cfg includes flood_msg so P1 anomaly code sees the single pulse definitions. |
| P4 telemetry | Snapshot/statistics/subscription C layouts remain proposals, not frozen exports. Review P3_INTERFACE_PROPOSAL.md before implementation. |

## Token and interface decisions

The common header intentionally ships no approved token values. Set four nonzero uint32 FLOOD_TOKEN_* values consistently outside Git after group agreement. Only the independent CRC test defines P1_SENSOR_TOKEN_VALUE=0x735431 as an explicit test fixture; it is not a production token. This test uses real frozen headers and the unmodified real P1 adapter, not a fake broker.

Telemetry reply/statistics/subscription ABI still needs group confirmation, as do reconnect anti-replay lifetime and peer/source identity policy. No extra wire structures were silently added. These open decisions do not block using the frozen sensor/common infrastructure.

## Verification and requirements coverage

make test cross-compiles with QNX gcc_ntox86_64, C11, _QNX_SOURCE, Wall/Wextra/Werror and executes on floodqnx. It currently runs seven tests: ABI, configuration, CRC (including mutation of every covered byte), real-time helpers, logger, unmodified P1 sensor logic and unmodified P1 ring buffer. P1 ring buffer uses the real common header with no mock. Sensor logic has no message ABI dependency but is included as a regression check.

QNX results: all seven PASS. Timer test receives three bounded 10-ms pulses; scheduler test verifies FIFO priority 30 and an intentional mismatch error. Logger stress: four producer threads, 8000 attempts, 256 accepted/written, 7744 dropped, high-water 256, trace_errors 0 on this run. These counts describe a deliberately starved writer on the one-CPU test, not normal application load. Python independently parsed CSV quoting/newlines and the final flush/restart record. Actual outputs are retained under ignored build/p3-verification/phase1; never treat this as broker or full-system acceptance.

make all fails explicitly with missing production source paths. This is the expected integration blocker, not a toolchain failure. No tests validate production broker reject logic or registered event delivery yet. No existing member source, scripts, tests or report was modified.

Coverage: shared requirements 3.2/3.3/3.4 infrastructure, P3's common-v1 portion of 6.2 and Phase 1 milestones 1.1–1.6. P3-01 through P3-11 broker acceptance belongs to later phases.

## Commits and next steps

The first five milestones are 3ebccd1 (ABI), 2940e84 (configuration), c4f9c88 (CRC), 539f634 (RT utilities), 2d02609 (logger). The sixth commit adds the build/test workflow and this handoff; use git log for its final hash. The final workflow override authorizes phase-level pushes and merges into main after acceptance and regression tests. No PR is required. Never bypass branch protection or force-push. Continue development on p3-broker after publication. Necessary member-side compatibility changes require minimal edits, regression checks and documentation in INTEGRATION_CONTRACTS.md.

## AI assistance record

Codex assisted implementation of the common infrastructure, tests, build system and documentation, and executed the recorded QNX checks. Git authorship uses the user's existing identity. The final academic AI declaration must disclose this assistance; Git authorship does not replace that declaration.
