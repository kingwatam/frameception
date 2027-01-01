import random
import unittest

from frameception.motion_reference import estimate_block, midpoint


class MotionReferenceTests(unittest.TestCase):
    def test_translation_has_backward_vector_and_true_midpoint(self):
        rng = random.Random(31)
        previous = [[rng.random() for _ in range(16)] for _ in range(16)]
        current = [[row[max(0, x - 2)] for x in range(16)] for row in previous]
        original_previous = [row[:] for row in previous]
        original_current = [row[:] for row in current]

        self.assertEqual(estimate_block(previous, current), (-2, 0, True))
        output = midpoint(previous, current)
        for y in range(16):
            for x in range(2, 15):
                self.assertAlmostEqual(output[y][x], previous[y][x - 1])
        self.assertEqual(previous, original_previous)
        self.assertEqual(current, original_current)

    def test_ambiguous_stationary_frame_prefers_zero_motion(self):
        frame = [[0.3] * 16 for _ in range(16)]
        self.assertEqual(estimate_block(frame, frame), (0, 0, True))
        self.assertEqual(midpoint(frame, frame), frame)

    def test_horizontal_and_vertical_motion_directions(self):
        rng = random.Random(97)
        previous = [[rng.random() for _ in range(16)] for _ in range(16)]
        for vx, vy in [(-2, 0), (0, 2), (0, -2), (2, 2), (-2, -2)]:
            with self.subTest(vx=vx, vy=vy):
                current = [
                    [
                        previous[max(0, min(y - vy, 15))][max(0, min(x - vx, 15))]
                        for x in range(16)
                    ]
                    for y in range(16)
                ]
                self.assertEqual(estimate_block(previous, current), (-vx, -vy, True))
                output = midpoint(previous, current)
                for y in range(2, 14):
                    for x in range(2, 14):
                        self.assertAlmostEqual(output[y][x], previous[y - vy // 2][x - vx // 2])

    def test_search_range_and_partial_edge_blocks(self):
        rng = random.Random(117)
        previous = [[rng.random() for _ in range(16)] for _ in range(16)]
        for vx in (-8, -4, 0, 4, 8):
            for vy in (-8, -4, 0, 4, 8):
                with self.subTest(vx=vx, vy=vy):
                    current = [
                        [
                            previous[max(0, min(y - vy, 15))][max(0, min(x - vx, 15))]
                            for x in range(16)
                        ]
                        for y in range(16)
                    ]
                    self.assertEqual(estimate_block(previous, current), (-vx, -vy, True))

        odd_size = [[rng.random() for _ in range(17)] for _ in range(11)]
        self.assertEqual(midpoint(odd_size, odd_size), odd_size)

    def test_large_mismatch_repeats_previous_block(self):
        previous = [[0.0] * 16 for _ in range(16)]
        current = [[1.0] * 16 for _ in range(16)]
        self.assertFalse(estimate_block(previous, current)[2])
        self.assertEqual(midpoint(previous, current), previous)

    def test_dimensions_are_checked(self):
        for previous, current in [([], []), ([[0]], []), ([[0]], [[0, 1]]),
                                  ([[0], [0, 1]], [[0], [0]])]:
            with self.subTest(previous=previous, current=current):
                with self.assertRaises(ValueError):
                    midpoint(previous, current)


if __name__ == "__main__":
    unittest.main()
