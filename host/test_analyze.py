import csv
import tempfile
import unittest
from pathlib import Path

from analyze import summarize_run


START_NS = 1_000_000_000
WINDOW_START_NS = START_NS + 10_000_000_000
WINDOW_END_NS = WINDOW_START_NS + 60_000_000_000


def event(ts_ns, module, name, seq=0, value1=0, value2=0, note=""):
    return {
        "ts_ns": ts_ns,
        "module": module,
        "thread": "test",
        "event": name,
        "seq": seq,
        "value1": value1,
        "value2": value2,
        "note": note,
    }


def stats_event(ts_ns, counts):
    return event(
        ts_ns,
        "aggregator",
        "BROKER_STATS",
        value1=25,
        value2=sum(counts),
        note="codes=" + ",".join(f"{value:016x}" for value in counts),
    )


class AnalyzerRegressionTests(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.run_dir = Path(self.temp_dir.name) / "run"
        self.run_dir.mkdir()
        (self.run_dir / "run_info.txt").write_text(
            "mode=resolution\nscenario=normal\nwarmup_s=10\n"
            "measured_duration_s=60\n",
            encoding="utf-8",
        )

    def tearDown(self):
        self.temp_dir.cleanup()

    def summarize(self, rows):
        all_rows = [event(START_NS, "main", "RUN_START"), *rows]
        with (self.run_dir / "events.csv").open("w", newline="", encoding="utf-8") as stream:
            writer = csv.DictWriter(
                stream,
                fieldnames=("ts_ns", "module", "thread", "event", "seq",
                            "value1", "value2", "note"),
            )
            writer.writeheader()
            writer.writerows(all_rows)
        return summarize_run(self.run_dir, None)

    def test_counts_two_replays_and_one_range_and_deduplicates_harness(self):
        rows = [
            event(WINDOW_START_NS + 1, "broker", "MSG_REJ", 10, 2, -5,
                  "src=2 code=-5 reason=replay"),
            event(WINDOW_START_NS + 2, "broker", "MSG_REJ", 11, 2, -5,
                  "src=2 code=-5 reason=replay"),
            event(WINDOW_START_NS + 3, "broker", "MSG_REJ", 12, 2, -7,
                  "src=2 code=-7 reason=range"),
            event(WINDOW_START_NS + 4, "fault_harness", "FAULT_CASE", 0, -5, -5,
                  "replayed_old_sequence"),
            event(WINDOW_START_NS + 5, "fault_harness", "FAULT_CASE", 0, -7, -7,
                  "out_of_range_value"),
        ]
        summary = self.summarize(rows)
        self.assertEqual(summary["reject_codes"], {"E_RANGE": 1, "E_REPLAY": 2})
        self.assertEqual(sum(summary["reject_codes"].values()), 3)
        self.assertEqual(summary["reject_count_source"], "broker_msg_rej_window")

    def test_no_rejection_events(self):
        summary = self.summarize([event(WINDOW_START_NS + 1, "broker", "MSG_OK")])
        self.assertEqual(summary["reject_codes"], {})
        self.assertEqual(summary["reject_count_source"], "none")

    def test_valid_zero_broker_snapshot_is_not_treated_as_missing(self):
        rows = [
            event(WINDOW_START_NS + 1, "fault_harness", "FAULT_CASE", 0, -5, -5,
                  "case result"),
            stats_event(WINDOW_START_NS + 2, [0] * 8),
        ]
        summary = self.summarize(rows)
        self.assertEqual(summary["broker_rejected"], 0)
        self.assertEqual(summary["reject_codes"], {})
        self.assertEqual(summary["reject_count_source"], "broker_cumulative_snapshot")
        self.assertIn("warm-up may be included", summary["reject_count_scope"])

    def test_cumulative_broker_counters_report_window_delta_and_keep_run_total(self):
        baseline = [0, 0, 0, 0, 4, 0, 0, 0]
        mid = [0, 0, 0, 0, 5, 0, 0, 0]
        end = [0, 0, 0, 0, 6, 0, 1, 0]
        after = [0, 0, 0, 0, 8, 0, 2, 0]
        rows = [
            stats_event(WINDOW_START_NS - 1_000_000, baseline),
            stats_event(WINDOW_START_NS + 1, mid),
            stats_event(WINDOW_END_NS - 1, end),
            stats_event(WINDOW_END_NS + 1, after),
        ]
        summary = self.summarize(rows)
        self.assertEqual(summary["reject_codes"], {"E_RANGE": 1, "E_REPLAY": 2})
        self.assertEqual(summary["broker_rejected"], 10)
        self.assertEqual(summary["reject_count_source"], "broker_cumulative_delta")
        self.assertEqual(summary["reject_count_start_ns"], WINDOW_START_NS - 1_000_000)
        self.assertEqual(summary["reject_count_end_ns"], WINDOW_END_NS - 1)
        self.assertIn("counter delta", summary["reject_count_scope"])

    def test_rejection_events_obey_measurement_window_boundaries(self):
        rows = [
            event(WINDOW_START_NS - 1, "broker", "MSG_REJ", 1, 2, -5),
            event(WINDOW_START_NS, "broker", "MSG_REJ", 2, 2, -5),
            event(WINDOW_END_NS - 1, "broker", "MSG_REJ", 3, 2, -7),
            event(WINDOW_END_NS, "broker", "MSG_REJ", 4, 2, -7),
        ]
        summary = self.summarize(rows)
        self.assertEqual(summary["reject_codes"], {"E_RANGE": 1, "E_REPLAY": 1})

    def test_queue_final_after_window_is_reported_as_whole_run(self):
        queue_final_ts = WINDOW_END_NS + 5_000_000_000
        summary = self.summarize([
            event(queue_final_ts, "main", "QUEUE_FINAL", value1=17, value2=6),
        ])
        self.assertEqual(summary["queue_high_water"], 17)
        self.assertEqual(summary["queue_drops"], 6)
        self.assertEqual(summary["queue_summary_scope"], "whole_run")
        self.assertEqual(summary["queue_final_ts_ns"], queue_final_ts)

    def test_fault_case_is_used_when_broker_rows_are_unavailable(self):
        summary = self.summarize([
            event(WINDOW_START_NS + 1, "fault_harness", "FAULT_CASE", 0, -8, -8,
                  "forbidden_actuate"),
        ])
        self.assertEqual(summary["reject_codes"], {"E_POLICY": 1})
        self.assertEqual(summary["reject_count_source"], "harness_fault_case_window")


if __name__ == "__main__":
    unittest.main()
