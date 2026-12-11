#!/usr/bin/env python3
"""Tests for scripts/check_fs_budget.py. Run: python3 -m unittest scripts/test_check_fs_budget.py"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_fs_budget as fb  # noqa: E402

COSTS = {"DIRECTORY_BLOCKS": 8, "LOGO_BLOCKS": 6, "FEED_BLOCKS": 4, "SPARE_BLOCKS": 2, "TEMP_BLOCKS": 4,
         "PROFILE_BLOCKS": 1, "MAX_PROFILES": 6}


def staged(files):
    d = tempfile.mkdtemp()
    for name, size in files.items():
        path = os.path.join(d, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(b"x" * size)
    return d


class Budget(unittest.TestCase):
    def test_blocks_round_up(self):
        self.assertEqual([fb.blocks(n) for n in (0, 1, 4096, 4097)], [0, 1, 1, 2])

    def test_budget_counts_console_and_total(self):
        b = fb.budget(staged({"www/app.js.gz": 5000, "www/style.css.gz": 100, "about.txt": 10}))
        self.assertEqual((b["console_blocks"], b["total_blocks"]), (3, 4))

    def test_console_over_target_fails(self):
        out = fb.problems({"console_blocks": 15, "total_blocks": 15}, COSTS, fs_blocks=48)
        self.assertTrue(any("15 blocks" in p and "14" in p for p in out), out)

    def test_within_budget(self):
        # 14 (owner 2026-12-11): 48 - 24 fixed - 6 profiles - 4 reserve.
        self.assertEqual(fb.problems({"console_blocks": 14, "total_blocks": 14}, COSTS, fs_blocks=48), [])

    def test_reserve_kept(self):
        # 9 + 8 + 6 + 4 + 2 + 6 + 4 = 39; 48 - 39 = 9 free. A total 6 blocks larger leaves 3: under the reserve.
        out = fb.problems({"console_blocks": 9, "total_blocks": 15}, COSTS, fs_blocks=48)
        self.assertTrue(any("reserve" in p and "3 free" in p for p in out), out)

    def test_reads_fs_size_from_partitions(self):
        self.assertEqual(fb.fs_blocks(), 0x30000 // 4096)

    def test_reads_costs_from_profile_cap(self):
        c = fb.costs()
        self.assertEqual(set(c), set(COSTS))
        self.assertEqual(c["MAX_PROFILES"], 6)


if __name__ == "__main__":
    unittest.main()
