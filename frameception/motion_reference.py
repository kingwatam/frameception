"""Small CPU reference for the experimental block-motion shader.

This operates on greyscale matrices for tests. It is not the Windows backend
and is not intended for real-time video.
"""


BLOCK = 16
SEARCH = 8
STEP = 2
ERROR_LIMIT = 2.4


def _dimensions(previous, current):
    if not previous or not previous[0] or len(previous) != len(current):
        raise ValueError("frames must be non-empty and have the same dimensions")
    width = len(previous[0])
    if any(len(row) != width for row in previous) or any(
        len(row) != width for row in current
    ):
        raise ValueError("frames must have the same rectangular dimensions")
    return width, len(previous)


def _at(frame, x, y, width, height):
    return frame[max(0, min(y, height - 1))][max(0, min(x, width - 1))]


def _estimate(previous, current, origin_x, origin_y, width, height):
    best_error = float("inf")
    best_distance = float("inf")
    best = (0, 0)
    for dy in range(-SEARCH, SEARCH + 1, STEP):
        for dx in range(-SEARCH, SEARCH + 1, STEP):
            error = 0.0
            for y in range(2, BLOCK, 4):
                for x in range(2, BLOCK, 4):
                    px, py = origin_x + x, origin_y + y
                    error += abs(
                        _at(current, px, py, width, height)
                        - _at(previous, px + dx, py + dy, width, height)
                    )
            distance = abs(dx) + abs(dy)
            if error < best_error - 0.000001 or (
                abs(error - best_error) <= 0.000001 and distance < best_distance
            ):
                best_error, best_distance, best = error, distance, (dx, dy)
    return *best, best_error <= ERROR_LIMIT


def estimate_block(previous, current, origin_x=0, origin_y=0):
    """Estimate a backward vector from the new frame to the old frame."""
    width, height = _dimensions(previous, current)
    return _estimate(previous, current, origin_x, origin_y, width, height)


def midpoint(previous, current):
    """Generate a greyscale midpoint without modifying either input."""
    width, height = _dimensions(previous, current)
    vectors = {
        (x, y): _estimate(previous, current, x, y, width, height)
        for y in range(0, height, BLOCK)
        for x in range(0, width, BLOCK)
    }
    output = []
    for y in range(height):
        row = []
        for x in range(width):
            dx, dy, valid = vectors[(x // BLOCK * BLOCK, y // BLOCK * BLOCK)]
            if not valid:
                row.append(previous[y][x])
                continue
            old = _at(previous, x + dx // 2, y + dy // 2, width, height)
            new = _at(current, x - dx // 2, y - dy // 2, width, height)
            row.append((old + new) / 2)
        output.append(row)
    return output
