# Supplementary timing results

pooled raw samples; linear interpolation (n-1)*p; common [epoch+10s,epoch+70s] interval, complete jobs only

- actuator: n=9; CPU max=0.001566 ms; elapsed max=0.002921 ms; defined response max=0.052509 ms.
- aggregator: n=240; CPU max=0.351002 ms; elapsed max=0.680954 ms; defined response max=19.015528 ms.
- aggregator_query: n=240; CPU max=N/A ms; elapsed max=0.652666 ms; defined response max=0.652666 ms.
- bridge: n=249; CPU max=0.213259 ms; elapsed max=7.101605 ms; defined response max=7.110670 ms.
- bridge_queue_scope: n=249; CPU max=N/A ms; elapsed max=0.447157 ms; defined response max=0.447157 ms.
- fusion: n=2400; CPU max=17.646765 ms; elapsed max=18.140909 ms; defined response max=18.157984 ms.
- sampler: n=2400; CPU max=0.356402 ms; elapsed max=18.183039 ms; defined response max=43.116018 ms.
- uplink: n=2399; CPU max=0.418779 ms; elapsed max=7.154043 ms; defined response max=103.506648 ms.
- uplink_alarm_lock_scope: n=2399; CPU max=N/A ms; elapsed max=0.206745 ms; defined response max=0.206745 ms.
- uplink_ipc: n=2399; CPU max=N/A ms; elapsed max=7.129621 ms; defined response max=7.129621 ms.
- watchdog: n=960; CPU max=0.097249 ms; elapsed max=0.106152 ms; defined response max=0.106152 ms.

Host-down: {"host_stop_confirmed_ns": 362007657342, "host_restart_ns": 392441922746, "host_absent_s": 30.434265404, "local_outputs": [{"ts_ns": "374363558783", "module": "sensor", "thread": "actuator", "event": "OUTPUT", "seq": "337", "value1": "2", "value2": "31289", "note": "latency_ns"}, {"ts_ns": "390563620599", "module": "sensor", "thread": "actuator", "event": "OUTPUT", "seq": "499", "value1": "3", "value2": "51997", "note": "latency_ns"}], "bridge_completions_while_host_absent": 32, "dashboard_recovered": true, "exit_status": "broker_exit=0 sensor_exit=0 telemetry_exit=0 trace_exit=0"}

All values are observed measurements, not WCET guarantees. Queue scope includes enqueue-lock acquisition and waiting until pop; alarm-lock scope includes waiting and protected copy. Fusion/uplink response starts at original sample acquisition, not pure record availability. Aggregator timer response uses the pre-arm timestamp as a conservative release estimate.