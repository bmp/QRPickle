"""Tests for scripts/gen_world_map.py. Run: python3 -m unittest scripts/test_world_map.py"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_world_map as g  # noqa: E402


class WorldMapTest(unittest.TestCase):
    def test_square_and_hole(self):
        # A 90 x 90 degree square with a 30 x 30 hole (even-odd), on an 8 x 4 grid of 45 degrees.
        outer = [[0, 0], [90, 0], [90, 90], [0, 90]]
        rows = g.rasterize([outer], w=8, h=4)
        self.assertEqual([r[4:6] for r in rows], [[True, True], [True, True], [False, False], [False, False]])
        self.assertFalse(any(rows[0][:4]) or any(rows[0][6:]))
        hole = [[30, 30], [60, 30], [60, 60], [30, 60]]
        rows = g.rasterize([outer, hole], w=24, h=12)  # 15 degrees a pixel: the hole is 2 x 2 pixels
        self.assertTrue(rows[1][12] and not rows[2][14] and not rows[3][15])

    def test_runs(self):
        self.assertEqual(g.runs([[True, True, False, True], [False] * 4, [True] * 4]), [[(0, 1), (3, 3)], [], [(0, 3)]])

    def test_generated_file_is_current(self):
        text = g.render()
        with open(os.path.join(g.ROOT, g.OUT), encoding="utf-8") as f:
            self.assertEqual(f.read(), text)
        self.assertIn("WORLD_MAP_ROW[WORLD_MAP_H + 1]", text)


if __name__ == "__main__":
    unittest.main()
