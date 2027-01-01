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
        self.assertEqual(result["nonzero_present_statuses"], 1)
        self.assertEqual(result["capture_timestamp_regressions"], 1)
        self.assertEqual(result["present_call_ms_median"], 6.0)
        self.assertEqual(result["receipt_interval_ms_median"], 41.0)
        self.assertEqual(result["present_attempt_interval_ms_median"], 40.0)
        self.assertEqual(result["receipt_to_return_ms_median"], 7.5)

    def test_one_frame_has_no_interval(self):
        data = HEADER + "1,100,100,101,102,1000,10,10,0,0\n"
        result = summarise(io.StringIO(data))
        self.assertIsNone(result["receipt_interval_ms_median"])
        self.assertEqual(result["present_call_ms_p95"], 1.0)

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
        ]
        for sample in samples:
            with self.subTest(sample=sample):
                with self.assertRaises(ValueError):
                    summarise(io.StringIO(sample))


if __name__ == "__main__":
    unittest.main()
