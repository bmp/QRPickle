"""Tests for scripts/about_credits.py.  Run: python3 -m unittest scripts/test_about_credits.py"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import about_credits  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class AboutCredits(unittest.TestCase):
    def test_libraries_from_the_real_notices(self):
        with open(os.path.join(ROOT, "THIRD_PARTY_NOTICES.md"), encoding="utf-8") as f:
            names = " ".join(r[0] for r in about_credits.firmware_rows(f.read()))
        for name in ("LVGL 9.6", "qrcodegen", "ArduinoJson", "ESPAsyncWebServer", "XPT2046_Touchscreen", "Sgp4",
                     "ESP-IDF 5.5", "TFT_eSPI", "Atkinson"):
            self.assertIn(name, names)
        self.assertNotIn("](", names)  # markdown links flattened
        self.assertNotIn("`", names)

    def test_markdown_flattened(self):
        notices = ("## In the firmware\n\n| Component | Licence | Copyright / source | Licence text |\n"
                   "|---|---|---|---|\n"
                   "| Foo `lib` 1.0 | MIT | © Bar, [bar/foo](https://x) | in the library |\n"
                   "| A font | OFL | © X | t |\n\n## In the documentation only\n| Doc thing | X | Y |\n")
        rows = about_credits.firmware_rows(notices)
        self.assertEqual(rows[0], ("Foo lib 1.0", "MIT", "© Bar, bar/foo"))
        self.assertEqual([r[0] for r in rows], ["Foo lib 1.0", "A font"])

    def test_sorted_into_kinds(self):
        notices = ("## In the firmware\n\n| Component | Licence | Copyright |\n|---|---|---|\n"
                   "| **LVGL** 9 | MIT | © LVGL Kft |\n"
                   "| Solar-terrestrial data (fetched at run time) | Free use | HAMQSL.com |\n"
                   "| Atkinson Hyperlegible font | SIL OFL 1.1 | © Braille Institute |\n\n## Elsewhere\n")
        data, fonts_images, software = about_credits.rows_by_kind(notices)
        self.assertEqual([r[0] for r in data], ["Solar-terrestrial data (fetched at run time)"])
        self.assertEqual([r[0] for r in fonts_images], ["Atkinson Hyperlegible font"])
        self.assertEqual(software[0], ("LVGL 9", "MIT", "© LVGL Kft"))


if __name__ == "__main__":
    unittest.main()
