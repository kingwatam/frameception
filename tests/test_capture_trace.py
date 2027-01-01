import io
import unittest
from contextlib import redirect_stdout
from unittest.mock import patch

from tools.capture_trace import FIELDS, main, summarise


HEADER = ",".join(FIELDS) + "\n"


class CaptureTraceTests(unittest.TestCase):
    def test_summary_uses_qpc_and_counts_drops(self):
        data = (
            HEADER
            + "1,100000,100,102,106,1000,1920,1080,0,0\n"
            + "3,90000,141,142,150,1000,1920,1080,1,1\n"
        )
        result = summarise(io.StringIO(data))
        self.assertEqual(result["present_attempts"], 2)
        self.assertEqual(result["superseded_before_traced_attempts"], 1)
        self.assertEqual(result["acquired_not_traced_between_attempts"], 1)
        self.assertEqual(result["acquired_before_first_trace"], 0)
        self.assertEqual(result["nonzero_present_statuses"], 1)
        self.assertEqual(result["capture_timestamp_regressions"], 1)
        self.assertEqual(result["present_call_ms_median"], 6.0)
        self.assertEqual(result["receipt_interval_ms_median"], 41.0)
        self.assertEqual(result["present_attempt_interval_ms_median"], 40.0)
        self.assertEqual(result["receipt_to_return_ms_median"], 7.5)
        self.assertEqual(result["capture_to_receipt_ms_median"], 111.0)
        self.assertIsNone(result["capture_interval_ms_median"])
        self.assertEqual(result["present_attempts_per_second"], 25.0)

    def test_one_frame_has_no_interval(self):
        data = HEADER + "1,100,100,101,102,1000,10,10,0,0\n"
        result = summarise(io.StringIO(data))
        self.assertIsNone(result["receipt_interval_ms_median"])
        self.assertEqual(result["present_call_ms_p95"], 1.0)
        self.assertIsNone(result["present_attempts_per_second"])

    def test_known_qpc_times_and_pacing(self):
        data = (
            HEADER
            + "1,9900000,1000000,1002000,1003000,1000000,1920,1080,0,0\n"
            + "2,10316670,1041667,1043667,1044667,1000000,1920,1080,0,0\n"
            + "3,10733340,1083334,1085334,1086334,1000000,1280,720,0,0\n"
        )
        result = summarise(io.StringIO(data))
        self.assertEqual(result["capture_to_receipt_ms_median"], 10.0)
        self.assertEqual(result["capture_to_receipt_ms_p99"], 10.0)
        self.assertEqual(result["capture_interval_ms_median"], 41.667)
        self.assertEqual(result["receipt_interval_ms_p99"], 41.667)
        self.assertEqual(result["present_call_ms_p99"], 1.0)
        self.assertEqual(result["receipt_to_return_ms_p99"], 3.0)
        self.assertAlmostEqual(result["present_attempts_per_second"], 23.999808, places=5)
        self.assertEqual(result["observed_size_changes"], 1)

    def test_clock_anomaly_is_reported_not_counted_as_latency(self):
        data = HEADER + "1,2000000,100,101,102,1000,10,10,0,0\n"
        result = summarise(io.StringIO(data))
        self.assertEqual(result["capture_to_receipt_negative"], 1)
        self.assertIsNone(result["capture_to_receipt_ms_median"])

    def test_mixed_clock_anomaly_suppresses_all_latency_percentiles(self):
        data = (
            HEADER
            + "1,2000000,100,101,102,1000,10,10,0,0\n"
            + "2,1000000,200,201,202,1000,10,10,0,0\n"
        )
        result = summarise(io.StringIO(data))
        self.assertEqual(result["capture_to_receipt_negative"], 1)
        self.assertEqual(result["capture_to_receipt_ms_min"], -100.0)
        self.assertEqual(result["capture_to_receipt_ms_max"], 100.0)
        self.assertIsNone(result["capture_to_receipt_ms_median"])
        self.assertIsNone(result["capture_to_receipt_ms_p95"])
        self.assertIsNone(result["capture_to_receipt_ms_p99"])

    def test_large_and_non_round_qpc_values_keep_precision(self):
        large = HEADER + "1,999999999900000,1000000000000000,1000000000000001,1000000000000002,10000000,10,10,0,0\n"
        result = summarise(io.StringIO(large))
        self.assertEqual(result["capture_to_receipt_ms_median"], 10.0)

        non_round = HEADER + "1,9999999,3579545,3579546,3579547,3579545,10,10,0,0\n"
        result = summarise(io.StringIO(non_round))
        self.assertAlmostEqual(result["capture_to_receipt_ms_median"], 0.0001)

    def test_repeated_capture_time_and_initial_omissions(self):
        data = (
            HEADER
            + "3,100,100,101,102,1000,10,10,2,0\n"
            + "4,100,200,201,202,1000,10,10,0,0\n"
        )
        result = summarise(io.StringIO(data))
        self.assertEqual(result["acquired_before_first_trace"], 2)
        self.assertEqual(result["capture_timestamp_repeats"], 1)
        self.assertEqual(result["capture_interval_ms_median"], 0)

    def test_cli_accepts_powershell_utf16_redirect(self):
        data = HEADER + "1,100,100,101,102,1000,10,10,0,0\n"
        output = io.StringIO()
        with (
            patch("sys.argv", ["capture_trace.py", "trace.csv"]),
            patch("tools.capture_trace.Path.open", return_value=io.BytesIO(data.encode("utf-16"))),
            redirect_stdout(output),
        ):
            self.assertEqual(main(), 0)
        self.assertIn("present_attempts: 1", output.getvalue())

    def test_malformed_input_is_rejected(self):
        samples = [
            "",
            HEADER,
            HEADER + "1,100,100,99,102,1000,10,10,0,0\n",
            HEADER + "1,100,100,101,102,0,10,10,0,0\n",
            HEADER + "1,100,100,101,102,1000,10,10,-1,0\n",
            HEADER + "1,100,100,101,102,1000,10,10,0,0,extra\n",
            HEADER + "1,100,100,101,102,1000,10,10,0,0\n"
            + "1,200,200,201,202,1000,10,10,0,0\n",
            HEADER + "1,100,100,101,102,1000,10,10,0,0\n"
            + "2,200,200,201,202,2000,10,10,0,0\n",
            HEADER + "1,100,100,101,110,1000,10,10,0,0\n"
            + "2,200,105,111,112,1000,10,10,0,0\n",
            HEADER + "1,100,100,101,102,1000,10,10,1,0\n",
            HEADER + "1,100,100,101,102,1000,10,10,0,0\n"
            + "2,200,200,201,202,1000,10,10,1,0\n",
            HEADER + "1,-100,100,101,102,1000,10,10,0,0\n",
        ]
        for sample in samples:
            with self.subTest(sample=sample):
                with self.assertRaises(ValueError):
                    summarise(io.StringIO(sample))


if __name__ == "__main__":
    unittest.main()
