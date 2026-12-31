"""The colors that `filter` writes, against reference.py. Needs no desktop."""
import unittest

import reference
from support import HOME, cli, read_png, write_png

STEPS = [0, 1, 5, 10, 20, 40, 64, 96, 128, 160, 192, 224, 250, 255]
COLORS = [(r, g, b) for r in STEPS for g in STEPS for b in STEPS] + [(v, v, v) for v in range(256)]
WIDTH = 50
PADDED = COLORS + [(0, 0, 0)] * (-len(COLORS) % WIDTH)
TOLERANCE = 1.0  # levels of 255, rounding included


class FilterColors(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = HOME / "colors.png"
        write_png(cls.source, WIDTH, len(PADDED) // WIDTH, PADDED)

    def check(self, kind, severity, mode):
        target = HOME / "filtered.png"
        extra = ["--correct"] if mode == "correct" else []
        answer = cli("filter", self.source, "--filter", kind, "--severity", severity, "--out", target, *extra)
        self.assertEqual((answer["filter"], answer["severity"], answer["mode"]), (kind, severity, mode))
        width, height, pixels = read_png(target)
        self.assertEqual((width, height), (WIDTH, len(PADDED) // WIDTH))
        for color, got in zip(PADDED, pixels):
            want = reference.apply(color, kind, severity, mode)
            self.assertLessEqual(max(abs(g - w) for g, w in zip(got, want)), TOLERANCE, (color, got, want))

    def test_all_filters(self):
        for kind in ("protan", "deutan", "tritan", "achroma", "none"):
            for severity in (0, 5, 30, 37, 50, 88, 100):
                for mode in ("simulate", "correct") if kind in ("protan", "deutan", "tritan") else ("simulate",):
                    with self.subTest(kind=kind, severity=severity, mode=mode):
                        self.check(kind, severity, mode)

    def test_gray_stays_gray(self):
        # Every model keeps the neutral axis.
        for kind in ("protan", "deutan", "tritan"):
            for value in range(0, 256, 15):
                for channel in reference.apply((value,) * 3, kind):
                    self.assertAlmostEqual(channel, value, delta=0.6)


if __name__ == "__main__":
    unittest.main()
