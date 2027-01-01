#!/usr/bin/env python3
"""Summarise the optional CSV trace emitted by the Windows preview."""

import argparse
import csv
import io
import statistics
import sys
from pathlib import Path


FIELDS = (
    "sequence", "capture_100ns", "receipt_qpc", "present_begin_qpc",
    "present_end_qpc", "qpc_hz", "width", "height", "superseded", "status",
)


def percentile(values, fraction):
    ordered = sorted(values)
    index = (len(ordered) - 1) * fraction
    lower = int(index)
    upper = min(lower + 1, len(ordered) - 1)
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (index - lower)


def summarise(stream):
    reader = csv.DictReader(stream)
    if tuple(reader.fieldnames or ()) != FIELDS:
        raise ValueError("unexpected CSV header")
    rows = []
    for line, raw in enumerate(reader, 2):
        try:
            if None in raw:
                raise ValueError("extra CSV fields")
            row = {name: int(raw[name]) for name in FIELDS}
        except (ValueError, TypeError, KeyError) as exc:
            raise ValueError(f"line {line}: invalid integer or field count") from exc
        if row["qpc_hz"] <= 0 or row["width"] <= 0 or row["height"] <= 0:
            raise ValueError(f"line {line}: invalid frequency or dimensions")
        if row["superseded"] < 0 or row["sequence"] <= 0:
            raise ValueError(f"line {line}: invalid sequence or drop count")
        if row["capture_100ns"] < 0 or row["receipt_qpc"] < 0:
            raise ValueError(f"line {line}: negative timestamp")
        if not row["receipt_qpc"] <= row["present_begin_qpc"] <= row["present_end_qpc"]:
            raise ValueError(f"line {line}: receipt/present timestamps are out of order")
        if rows:
            previous = rows[-1]
            if row["qpc_hz"] != previous["qpc_hz"]:
                raise ValueError(f"line {line}: QPC frequency changed")
            if row["sequence"] <= previous["sequence"]:
                raise ValueError(f"line {line}: sequence did not increase")
            if row["receipt_qpc"] < previous["present_end_qpc"]:
                raise ValueError(f"line {line}: sequential present attempts overlap")
            if row["superseded"] >= row["sequence"] - previous["sequence"]:
                raise ValueError(f"line {line}: superseded count exceeds acquisitions")
        elif row["superseded"] >= row["sequence"]:
            raise ValueError(f"line {line}: superseded count exceeds acquisitions")
        rows.append(row)
    if not rows:
        raise ValueError("trace has no present attempts")

    freq = rows[0]["qpc_hz"]
    ms = 1000.0 / freq
    present = [(r["present_end_qpc"] - r["present_begin_qpc"]) * ms for r in rows]
    receipt_to_return = [
        (r["present_end_qpc"] - r["receipt_qpc"]) * ms for r in rows
    ]
    intervals = [
        (right["receipt_qpc"] - left["receipt_qpc"]) * ms
        for left, right in zip(rows, rows[1:])
    ]
    present_intervals = [
        (right["present_begin_qpc"] - left["present_begin_qpc"]) * ms
        for left, right in zip(rows, rows[1:])
    ]
    capture_intervals = [
        (right["capture_100ns"] - left["capture_100ns"]) / 10_000.0
        for left, right in zip(rows, rows[1:])
        if right["capture_100ns"] >= left["capture_100ns"]
    ]
    # SystemRelativeTime is in 100 ns units on the QPC clock. Use integer
    # arithmetic for the subtraction before converting to milliseconds.
    capture_to_receipt = [
        (r["receipt_qpc"] * 10_000_000 - r["capture_100ns"] * freq)
        / (freq * 10_000)
        for r in rows
    ]
    negative_capture_ages = sum(value < 0 for value in capture_to_receipt)
    # A negative difference means the two observed timestamps did not behave
    # as a simple capture-before-receipt latency. Do not report a biased
    # percentile over only the positive samples.
    valid_capture_ages = capture_to_receipt if not negative_capture_ages else []
    elapsed_ticks = rows[-1]["present_begin_qpc"] - rows[0]["present_begin_qpc"]
    return {
        "present_attempts": len(rows),
        "nonzero_present_statuses": sum(r["status"] != 0 for r in rows),
        "superseded_before_traced_attempts": sum(r["superseded"] for r in rows),
        "acquired_before_first_trace": rows[0]["sequence"] - 1,
        "acquired_not_traced_between_attempts": sum(
            right["sequence"] - left["sequence"] - 1
            for left, right in zip(rows, rows[1:])
        ),
        "capture_timestamp_regressions": sum(
            right["capture_100ns"] < left["capture_100ns"]
            for left, right in zip(rows, rows[1:])
        ),
        "capture_timestamp_repeats": sum(
            right["capture_100ns"] == left["capture_100ns"]
            for left, right in zip(rows, rows[1:])
        ),
        "capture_to_receipt_negative": negative_capture_ages,
        "capture_to_receipt_ms_min": min(capture_to_receipt),
        "capture_to_receipt_ms_max": max(capture_to_receipt),
        "capture_to_receipt_ms_median": (
            statistics.median(valid_capture_ages) if valid_capture_ages else None
        ),
        "capture_to_receipt_ms_p95": (
            percentile(valid_capture_ages, 0.95) if valid_capture_ages else None
        ),
        "capture_to_receipt_ms_p99": (
            percentile(valid_capture_ages, 0.99) if valid_capture_ages else None
        ),
        "present_call_ms_median": statistics.median(present),
        "present_call_ms_p95": percentile(present, 0.95),
        "present_call_ms_p99": percentile(present, 0.99),
        "receipt_to_return_ms_median": statistics.median(receipt_to_return),
        "receipt_to_return_ms_p95": percentile(receipt_to_return, 0.95),
        "receipt_to_return_ms_p99": percentile(receipt_to_return, 0.99),
        "capture_interval_ms_median": (
            statistics.median(capture_intervals) if capture_intervals else None
        ),
        "receipt_interval_ms_median": statistics.median(intervals) if intervals else None,
        "receipt_interval_ms_p95": percentile(intervals, 0.95) if intervals else None,
        "receipt_interval_ms_p99": percentile(intervals, 0.99) if intervals else None,
        "present_attempt_interval_ms_median": (
            statistics.median(present_intervals) if present_intervals else None
        ),
        "present_attempt_interval_ms_p95": (
            percentile(present_intervals, 0.95) if present_intervals else None
        ),
        "present_attempt_interval_ms_p99": (
            percentile(present_intervals, 0.99) if present_intervals else None
        ),
        "present_attempts_per_second": (
            (len(rows) - 1) * freq / elapsed_ticks if elapsed_ticks > 0 else None
        ),
        "observed_size_changes": sum(
            (right["width"], right["height"]) != (left["width"], left["height"])
            for left, right in zip(rows, rows[1:])
        ),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="CSV file, containing no window titles")
    args = parser.parse_args()
    try:
        with args.trace.open("rb") as raw:
            bom = raw.read(4)
            raw.seek(0)
            encoding = "utf-16" if bom.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
            with io.TextIOWrapper(raw, encoding=encoding, newline="") as text:
                result = summarise(text)
    except (OSError, UnicodeError, ValueError) as exc:
        print(f"Cannot read trace: {exc}", file=sys.stderr)
        return 1
    for key, value in result.items():
        print(f"{key}: {value}")
    print("Capture time is compositor time, not media PTS; capture-to-receipt uses QPC.")
    print("Receipt is sampled after the frame-pool drain, not at the FrameArrived event.")
    print("Present attempts and return times do not measure display scan-out or end-to-end latency.")
    print("Timing statistics cover traced present attempts, including nonzero present statuses.")
    print("Sequence gaps cover acquired frames omitted between traced attempts, not capture-pool loss.")
    print("The superseded count overlaps with sequence gaps; do not add them together.")
    print("Capture intervals exclude timestamp regressions but include repeats.")
    if result["capture_to_receipt_negative"]:
        print("Capture-to-receipt percentiles were suppressed because some differences were negative.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
