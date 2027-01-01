"""A bounded, latest-frame buffer for capture experiments.

This is a portable reference implementation, not a Windows capture backend.
"""

from collections import deque
from dataclasses import dataclass
from threading import Lock
from time import monotonic_ns
from typing import Any, Callable


@dataclass(frozen=True, slots=True)
class CapturedFrame:
    generation: int
    sequence: int
    received_ns: int
    capture_timestamp_ns: int | None
    payload: Any


class LatestFrameBuffer:
    """Keep recent frames while recording every reason for a drop.

    ``received_ns`` and the supplied clock must share a monotonic clock domain.
    Capture timestamps are kept as metadata and are not used to calculate age.
    Payloads are passed through by reference; GPU synchronisation and resource
    ownership belong to the eventual platform-specific capture adapter.
    """

    def __init__(
        self,
        capacity: int,
        max_age_ns: int | None = None,
        clock: Callable[[], int] = monotonic_ns,
    ):
        if not isinstance(capacity, int) or isinstance(capacity, bool):
            raise TypeError("capacity must be an integer")
        if capacity < 1:
            raise ValueError("capacity must be at least one")
        if max_age_ns is not None and (
            not isinstance(max_age_ns, int) or isinstance(max_age_ns, bool)
        ):
            raise TypeError("max_age_ns must be an integer")
        if max_age_ns is not None and max_age_ns < 0:
            raise ValueError("max_age_ns must be non-negative")
        self._capacity = capacity
        self._max_age_ns = max_age_ns
        self._clock = clock
        self._frames = deque()
        self._lock = Lock()
        self._generation = 0
        self._last_sequence = None
        self._last_received_ns = None
        self._closed = False
        self._counts = {
            "accepted": 0,
            "delivered": 0,
            "overflow": 0,
            "superseded": 0,
            "expired": 0,
            "reset_dropped": 0,
            "close_dropped": 0,
        }

    def push(self, frame: CapturedFrame) -> None:
        with self._lock:
            if self._closed:
                raise RuntimeError("buffer is closed")
            if frame.generation != self._generation:
                raise ValueError("frame belongs to a different generation")
            if any(
                not isinstance(value, int) or isinstance(value, bool)
                for value in (frame.sequence, frame.received_ns)
            ):
                raise TypeError("sequence and receipt time must be integers")
            if frame.sequence < 0 or frame.received_ns < 0:
                raise ValueError("sequence and receipt time must be non-negative")
            if self._last_sequence is not None and frame.sequence <= self._last_sequence:
                raise ValueError("frame sequence must increase")
            if self._last_received_ns is not None and frame.received_ns < self._last_received_ns:
                raise ValueError("receipt time must not move backwards")
            if len(self._frames) == self._capacity:
                self._frames.popleft()
                self._counts["overflow"] += 1
            self._frames.append(frame)
            self._last_sequence = frame.sequence
            self._last_received_ns = frame.received_ns
            self._counts["accepted"] += 1

    def take_latest(self) -> CapturedFrame | None:
        """Return the newest frame, dropping older or expired queued frames."""
        with self._lock:
            if not self._frames:
                return None
            latest = self._frames[-1]
            if self._max_age_ns is not None:
                now = self._clock()
                if now < latest.received_ns:
                    raise ValueError("receipt and age clocks are inconsistent")
                if now - latest.received_ns > self._max_age_ns:
                    self._counts["expired"] += len(self._frames)
                    self._frames.clear()
                    return None
            self._counts["superseded"] += len(self._frames) - 1
            self._frames.clear()
            self._counts["delivered"] += 1
            return latest

    def reset(self) -> int:
        """Discard queued frames and return a new capture generation."""
        with self._lock:
            if self._closed:
                raise RuntimeError("buffer is closed")
            self._counts["reset_dropped"] += len(self._frames)
            self._frames.clear()
            self._generation += 1
            self._last_sequence = None
            self._last_received_ns = None
            return self._generation

    def close(self) -> None:
        with self._lock:
            if not self._closed:
                self._counts["close_dropped"] += len(self._frames)
                self._frames.clear()
                self._closed = True

    def stats(self) -> dict:
        with self._lock:
            return {
                **self._counts,
                "depth": len(self._frames),
                "capacity": self._capacity,
                "generation": self._generation,
                "closed": self._closed,
            }
