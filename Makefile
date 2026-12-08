# QNX SDP 8.0 x86_64; initialize qnxsdp-env before invoking make.
.DEFAULT_GOAL := all
ifeq ($(OS),Windows_NT)
SHELL := cmd.exe
.SHELLFLAGS := /d /c
endif
QCC ?= qcc
PYTHON ?= python
OUT := build/common-v1
CPPFLAGS += -D_QNX_SOURCE -Icommon -Isensor_node
CFLAGS += -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror
HEADERS := $(wildcard common/*.h)
COMMON := common/crc32.c common/rt_util.c common/tlog.c
SENSOR := sensor_node/main.c sensor_node/p1_options.c sensor_node/p1_runtime.c sensor_node/sampler.c sensor_node/ringbuf.c sensor_node/fusion.c sensor_node/p1_sensor_logic.c sensor_node/p1_cpb.c sensor_node/p1_anomaly.c sensor_node/p1_cpa_sync.c sensor_node/p1_uplink_adapter.c sensor_node/p1_log.c sensor_node/uplink.c sensor_node/shared_state.c sensor_node/actuator.c sensor_node/watchdog.c sensor_node/cpa_test.c
BROKER := broker/events.c broker/broker.c broker/validate.c broker/policy.c broker/state.c
TELEMETRY := telemetry/telemetry.c telemetry/bridge.c telemetry/harness.c
REQUIRED := $(SENSOR) $(BROKER) $(TELEMETRY) sensor_node/shared_state.h sensor_node/watchdog.h
MISSING := $(filter-out $(wildcard $(REQUIRED)),$(REQUIRED))
TOKEN_DEFS = -DFLOOD_TOKEN_SENSOR=$(FLOOD_TOKEN_SENSOR) -DFLOOD_TOKEN_ACTUATOR=$(FLOOD_TOKEN_ACTUATOR) -DFLOOD_TOKEN_TELEMETRY=$(FLOOD_TOKEN_TELEMETRY) -DFLOOD_TOKEN_HARNESS=$(FLOOD_TOKEN_HARNESS) -DP1_SENSOR_TOKEN_VALUE=$(FLOOD_TOKEN_SENSOR)
TEST_NAMES := test_abi test_cfg test_crc test_rt test_log test_sensor_logic test_ringbuf test_headers_1 test_headers_2 test_headers_3 test_headers_4
TEST_BINS := $(addprefix $(OUT)/,$(TEST_NAMES))
.PHONY: all check-production common-tests test clean baseline resolution pi_only
all: check-production
	$(QCC) $(CFLAGS) $(CPPFLAGS) $(TOKEN_DEFS) $(SENSOR) $(COMMON) -o $(OUT)/sensor_node
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DTLOG_CAPACITY=2048 $(TOKEN_DEFS) $(BROKER) $(COMMON) -o $(OUT)/ipc_security_broker
	$(QCC) $(CFLAGS) $(CPPFLAGS) $(TOKEN_DEFS) $(TELEMETRY) $(COMMON) -lsocket -o $(OUT)/telemetry_genai_client
check-production: | $(OUT)
ifneq ($(strip $(MISSING)),)
	$(error Production sources missing: $(MISSING). Use common-tests or test for independent verification)
endif
ifeq ($(strip $(FLOOD_TOKEN_SENSOR)),)
	$(error Set all four FLOOD_TOKEN_* demonstration tokens; no approved default exists)
endif
ifeq ($(strip $(FLOOD_TOKEN_ACTUATOR)),)
	$(error Missing FLOOD_TOKEN_ACTUATOR)
endif
ifeq ($(strip $(FLOOD_TOKEN_TELEMETRY)),)
	$(error Missing FLOOD_TOKEN_TELEMETRY)
endif
ifeq ($(strip $(FLOOD_TOKEN_HARNESS)),)
	$(error Missing FLOOD_TOKEN_HARNESS)
endif
$(OUT):
ifeq ($(OS),Windows_NT)
	@if not exist "$(subst /,\,$(OUT))" mkdir "$(subst /,\,$(OUT))"
else
	mkdir -p $(OUT)
endif
common-tests: $(TEST_BINS)
$(OUT)/test_abi: broker/tests/test_abi.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) $< -o $@
$(OUT)/test_cfg: broker/tests/test_cfg.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) $< -o $@
$(OUT)/test_crc: broker/tests/test_crc.c common/crc32.c sensor_node/p1_uplink_adapter.c $(HEADERS) sensor_node/p1_uplink_adapter.h | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DP1_SENSOR_TOKEN_VALUE=0x735431 broker/tests/test_crc.c common/crc32.c sensor_node/p1_uplink_adapter.c -o $@
$(OUT)/test_rt: broker/tests/test_rt.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/test_rt.c common/rt_util.c -o $@
$(OUT)/test_log: broker/tests/test_log.c common/tlog.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/test_log.c common/tlog.c common/rt_util.c -o $@
$(OUT)/test_sensor_logic: sensor_node/tests/test_sensor_logic.c sensor_node/p1_sensor_logic.c sensor_node/p1_options.c sensor_node/p1_sensor_logic.h sensor_node/p1_options.h $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) sensor_node/tests/test_sensor_logic.c sensor_node/p1_sensor_logic.c sensor_node/p1_options.c -o $@
$(OUT)/test_ringbuf: sensor_node/tests/test_ringbuf.c sensor_node/ringbuf.c sensor_node/ringbuf.h $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) sensor_node/tests/test_ringbuf.c sensor_node/ringbuf.c -o $@
test: common-tests
ifeq ($(OS),Windows_NT)
	$(PYTHON) broker/tests/run_qnx_tests.py
else
	@set -e; for name in $(TEST_NAMES); do ./$(OUT)/$$name; done
endif
# Mode targets run on QNX after all production dependencies are integrated.
baseline resolution pi_only: all
ifeq ($(OS),Windows_NT)
	$(error Deploy production binaries and run mode targets on QNX; host execution is unsupported)
else
	@set -e; pids=""; trap 'kill $$pids 2>/dev/null || true' EXIT INT TERM; \
	./$(OUT)/ipc_security_broker --mode=$@ --duration=65 & pids="$$!"; \
	./$(OUT)/sensor_node --mode=$@ --duration=60 --seed=42 --scenario=normal & pids="$$pids $$!"; \
	./$(OUT)/telemetry_genai_client --mode=$@ --duration=60 & pids="$$pids $$!"; \
	for pid in $$pids; do wait $$pid; done
endif
clean:
ifeq ($(OS),Windows_NT)
	@if exist "build\common-v1" rmdir /s /q "build\common-v1"
else
	rm -rf build/common-v1
endif

# Independent Phase 2 service; no validate/policy modules are claimed yet.
.PHONY: broker-basic
broker-basic: $(OUT)/ipc_security_broker
$(OUT)/ipc_security_broker: broker/events.c broker/events.h broker/broker.c broker/test_protocol.h broker/policy.c broker/policy.h broker/validate.c broker/validate.h broker/state.c broker/state.h $(COMMON) $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DTLOG_CAPACITY=2048 broker/events.c broker/broker.c broker/policy.c broker/validate.c broker/state.c $(COMMON) -o $@

.PHONY: broker-client
broker-client: $(OUT)/ipc_smoke_client
$(OUT)/ipc_smoke_client: broker/tests/ipc_smoke_client.c broker/test_protocol.h $(HEADERS) common/rt_util.c | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker broker/tests/ipc_smoke_client.c common/rt_util.c -o $@

.PHONY: test-broker
test-broker: broker-basic broker-client
	$(PYTHON) broker/tests/run_broker_tests.py

.PHONY: security-structure
security-structure: $(OUT)/test_validate
$(OUT)/test_validate: broker/tests/test_validate.c broker/validate.c broker/state.c broker/state.h broker/validate.h common/crc32.c sensor_node/p1_uplink_adapter.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker -DP1_SENSOR_TOKEN_VALUE=0x735431 broker/tests/test_validate.c broker/validate.c broker/state.c common/crc32.c sensor_node/p1_uplink_adapter.c -o $@

$(OUT)/test_headers_%: broker/tests/test_headers.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DHEADER_ORDER=$* broker/tests/test_headers.c -o $@

.PHONY: security-state
security-state: $(OUT)/test_state
$(OUT)/test_state: broker/tests/test_state.c broker/state.c broker/state.h broker/validate.c broker/validate.h common/crc32.c sensor_node/p1_uplink_adapter.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker -DP3_STATE_TEST_HOOKS -DP1_SENSOR_TOKEN_VALUE=0x735431 broker/tests/test_state.c broker/state.c broker/validate.c common/crc32.c sensor_node/p1_uplink_adapter.c -o $@

.PHONY: security-content
security-content: $(OUT)/test_content
$(OUT)/test_content: broker/tests/test_content.c broker/validate.c broker/validate.h broker/state.c broker/state.h common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker broker/tests/test_content.c broker/validate.c broker/state.c common/crc32.c common/rt_util.c -o $@

.PHONY: test-security
test-security: broker-basic security-structure security-state security-content $(OUT)/test_policy $(OUT)/security_client
	$(PYTHON) broker/tests/run_security_tests.py
$(OUT)/security_client: broker/tests/security_client.c sensor_node/p1_uplink_adapter.c common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker -DP1_SENSOR_TOKEN_VALUE=0x735431 broker/tests/security_client.c sensor_node/p1_uplink_adapter.c common/crc32.c common/rt_util.c -o $@

$(OUT)/test_policy: broker/tests/test_policy.c broker/policy.c broker/policy.h broker/validate.c broker/validate.h broker/state.c broker/state.h common/crc32.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker broker/tests/test_policy.c broker/policy.c broker/validate.c broker/state.c common/crc32.c -o $@

.PHONY: test-telemetry
test-telemetry: broker-basic $(OUT)/telemetry_test_client
	$(PYTHON) broker/tests/run_telemetry_tests.py
$(OUT)/telemetry_test_client: broker/test_assert.h broker/tests/telemetry_client.c common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/telemetry_client.c common/crc32.c common/rt_util.c -o $@

.PHONY: test-events
test-events: broker-basic broker-client $(OUT)/event_test_client $(OUT)/ipc_security_broker_event_test $(OUT)/event_lifecycle_client $(OUT)/test_event_log_drops
	$(PYTHON) broker/tests/run_event_tests.py
	$(PYTHON) broker/tests/run_disconnect_tests.py
	$(PYTHON) broker/tests/run_event_lifecycle_tests.py
	$(PYTHON) broker/tests/run_event_log_drop_tests.py
$(OUT)/event_test_client: broker/test_assert.h broker/tests/event_client.c common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/event_client.c common/crc32.c common/rt_util.c -o $@

$(OUT)/ipc_security_broker_event_test: $(BROKER) broker/events.h broker/policy.h broker/validate.h broker/state.h $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DTLOG_CAPACITY=2048 -DP3_EVENT_TEST_HOOKS $(BROKER) $(COMMON) -o $@

$(OUT)/event_lifecycle_client: broker/tests/event_lifecycle_client.c common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/event_lifecycle_client.c common/crc32.c common/rt_util.c -o $@
$(OUT)/test_event_log_drops: broker/tests/test_event_log_drops.c broker/events.c broker/events.h common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker -DP3_EVENT_TEST_HOOKS broker/events.c broker/tests/test_event_log_drops.c common/rt_util.c -o $@

.PHONY: test-recovery test-reply-failure
test-recovery: broker-basic $(OUT)/recovery_test_client
	$(PYTHON) broker/tests/run_recovery_tests.py
test-reply-failure: $(OUT)/ipc_security_broker_reply_gate $(OUT)/reply_failure_client
	$(PYTHON) broker/tests/run_reply_failure_tests.py
$(OUT)/ipc_security_broker_reply_gate: $(BROKER) broker/events.h broker/policy.h broker/validate.h broker/state.h $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DTLOG_CAPACITY=2048 -DP3_TEST_REPLY_GATE $(BROKER) $(COMMON) -o $@
$(OUT)/reply_failure_client: broker/tests/reply_failure_client.c common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/reply_failure_client.c common/crc32.c common/rt_util.c -o $@
$(OUT)/recovery_test_client: broker/test_assert.h broker/tests/recovery_client.c broker/test_protocol.h common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -Ibroker broker/tests/recovery_client.c common/rt_util.c -o $@

.PHONY: p3-test-client
p3-test-client: $(OUT)/test_client
$(OUT)/test_client: broker/test_client.c | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) $< -o $@

.PHONY: p3-monitor
p3-monitor: $(OUT)/p3_monitor
ifeq ($(strip $(FLOOD_TOKEN_TELEMETRY)),)
$(OUT)/p3_monitor:
	$(error Set FLOOD_TOKEN_TELEMETRY explicitly; the monitor has no token default)
else
$(OUT)/p3_monitor: broker/p3_monitor.c common/crc32.c common/rt_util.c common/flood_msg.h common/flood_cfg.h common/crc32.h common/rt_util.h | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) -DFLOOD_TOKEN_TELEMETRY=$(FLOOD_TOKEN_TELEMETRY) broker/p3_monitor.c common/crc32.c common/rt_util.c -o $@
endif

# Actual QNX P3 acceptance is part of make test, not a host-only mock.
test: test-security test-telemetry test-events test-recovery test-reply-failure test-broker
test-security test-telemetry test-events test-recovery: p3-test-client

.PHONY: test-longrun test-clock-overhead acceptance
test-longrun: broker-basic $(OUT)/longrun_test_client
	$(PYTHON) broker/tests/run_longrun_tests.py
$(OUT)/longrun_test_client: broker/test_assert.h broker/tests/longrun_client.c common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/longrun_client.c common/crc32.c common/rt_util.c -o $@
test-clock-overhead: $(OUT)/clock_overhead_client
	$(PYTHON) broker/tests/run_clock_overhead.py
$(OUT)/clock_overhead_client: broker/tests/clock_overhead.c | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) $< -o $@
acceptance: test test-longrun test-clock-overhead

.PHONY: test-integration
test-integration: broker-basic
	$(PYTHON) broker/tests/run_member_integration.py
$(OUT)/member_probe_client: broker/tests/member_probe_client.c broker/test_assert.h common/crc32.c common/rt_util.c $(HEADERS) | $(OUT)
	$(QCC) $(CFLAGS) $(CPPFLAGS) broker/tests/member_probe_client.c common/crc32.c common/rt_util.c -o $@
