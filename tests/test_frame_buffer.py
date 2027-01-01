import threading
import unittest

from frameception.frame_buffer import CapturedFrame, LatestFrameBuffer


def frame(sequence, received=None, generation=0, payload=None, capture=None):
    return CapturedFrame(
        generation, sequence, sequence if received is None else received, capture, payload
    )


class LatestFrameBufferTests(unittest.TestCase):
    def test_overflow_latest_and_payload_identity(self):
        buffer = LatestFrameBuffer(2)
        payload = object()
        buffer.push(frame(0))
        buffer.push(frame(1))
        buffer.push(frame(2, payload=payload))
        self.assertIs(buffer.take_latest().payload, payload)
        self.assertIsNone(buffer.take_latest())
        self.assertEqual(
            (buffer.stats()["overflow"], buffer.stats()["superseded"], buffer.stats()["delivered"]),
            (1, 1, 1),
        )

    def test_age_uses_receipt_clock_not_capture_timestamp(self):
        clock = [30]
        buffer = LatestFrameBuffer(3, max_age_ns=10, clock=lambda: clock[0])
        buffer.push(frame(0, received=19, capture=1_000_000))
        buffer.push(frame(1, received=20, capture=-1))
        self.assertEqual(buffer.take_latest().sequence, 1)
        buffer.push(frame(2, received=20, capture=2_000_000))
        buffer.push(frame(3, received=20))
        clock[0] = 31
        self.assertIsNone(buffer.take_latest())
        self.assertEqual(buffer.stats()["expired"], 2)

    def test_inconsistent_age_clock_does_not_discard_data(self):
        buffer = LatestFrameBuffer(1, max_age_ns=10, clock=lambda: 9)
        buffer.push(frame(0, received=10))
        with self.assertRaises(ValueError):
            buffer.take_latest()
        self.assertEqual(buffer.stats()["depth"], 1)

    def test_reset_rejects_late_frames_from_previous_capture(self):
        buffer = LatestFrameBuffer(2)
        buffer.push(frame(99, received=100))
        generation = buffer.reset()
        with self.assertRaises(ValueError):
            buffer.push(frame(100, received=101))
        buffer.push(frame(0, received=1, generation=generation))
        self.assertEqual(buffer.take_latest().sequence, 0)
        self.assertEqual(buffer.stats()["reset_dropped"], 1)

    def test_sequence_and_receipt_validation(self):
        buffer = LatestFrameBuffer(2)
        buffer.push(frame(2, received=5))
        for bad in (frame(2, received=5), frame(1, received=6), frame(3, received=4)):
            with self.assertRaises(ValueError):
                buffer.push(bad)
        self.assertEqual(buffer.stats()["accepted"], 1)
        self.assertEqual(buffer.stats()["depth"], 1)

    def test_close_is_idempotent(self):
        buffer = LatestFrameBuffer(1)
        buffer.push(frame(0))
        buffer.close()
        buffer.close()
        self.assertEqual(buffer.stats()["close_dropped"], 1)
        self.assertTrue(buffer.stats()["closed"])
        self.assertIsNone(buffer.take_latest())
        with self.assertRaises(RuntimeError):
            buffer.push(frame(1))
        with self.assertRaises(RuntimeError):
            buffer.reset()

    def test_limits(self):
        with self.assertRaises(ValueError):
            LatestFrameBuffer(0)
        with self.assertRaises(ValueError):
            LatestFrameBuffer(1, max_age_ns=-1)
        for capacity in (1.5, True):
            with self.assertRaises(TypeError):
                LatestFrameBuffer(capacity)
        with self.assertRaises(TypeError):
            LatestFrameBuffer(1, max_age_ns=1.5)
        buffer = LatestFrameBuffer(1)
        with self.assertRaises(TypeError):
            buffer.push(frame(0.5))

    def test_threaded_accounting_and_order(self):
        buffer = LatestFrameBuffer(3)
        finished = threading.Event()
        delivered = []

        def produce():
            for i in range(1000):
                buffer.push(frame(i))
            finished.set()

        def consume():
            while not finished.is_set() or buffer.stats()["depth"]:
                item = buffer.take_latest()
                if item is not None:
                    delivered.append(item.sequence)
                else:
                    finished.wait(0.001)

        producer = threading.Thread(target=produce)
        consumer = threading.Thread(target=consume)
        consumer.start()
        producer.start()
        producer.join()
        consumer.join()
        stats = buffer.stats()
        self.assertEqual(delivered, sorted(set(delivered)))
        self.assertEqual(stats["accepted"], 1000)
        self.assertEqual(
            stats["accepted"],
            stats["delivered"] + stats["overflow"] + stats["superseded"] + stats["depth"],
        )


if __name__ == "__main__":
    unittest.main()
