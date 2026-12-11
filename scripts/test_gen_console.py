#!/usr/bin/env python3
"""Tests for scripts/gen_console.py. Run: python3 -m unittest scripts/test_gen_console.py"""
import copy
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_console  # noqa: E402

KEYS = ["callsign", "apikey", "theme_id"]
OPTIONS = {"OPENWEATHER", "PSK"}
BASE = {
    "setting": [
        {"key": "callsign", "group": "station", "section": "Station", "label": "Callsign", "type": "text"},
        {"key": "apikey", "group": "services", "section": "Weather", "label": "Key", "type": "secret",
         "option": "OPENWEATHER", "account": 5},
        {"key": "theme_id", "group": "screen", "section": "Display", "label": "Theme", "type": "choice",
         "choices": [{"value": 0, "label": "Classic"}]},
    ],
    "panel": [{"id": "board", "group": "hardware", "section": "Board", "label": "Board"}],
}


def problems(change=None, keys=KEYS):
    d = copy.deepcopy(BASE)
    if change:
        change(d)
    return gen_console.problems(d, keys, OPTIONS)


class Problems(unittest.TestCase):
    def test_base_is_valid(self):
        self.assertEqual(problems(), [])

    def test_repository_source_is_valid(self):
        self.assertEqual(gen_console.run(check=True), [])

    def test_every_firmware_key_needs_an_entry(self):
        self.assertIn("unit_temp: in config_json, not in docs/settings.toml", problems(keys=KEYS + ["unit_temp"]))

    def test_entry_without_firmware_key(self):
        def add(d):
            d["setting"].append({"key": "nope", "group": "station", "section": "S", "label": "L", "type": "text"})
        self.assertIn("nope: in docs/settings.toml, not in config_json", problems(add))

    def test_api_only_entry_needs_no_firmware_key(self):
        def add(d):
            d["setting"].append({"key": "admin_pw", "group": "network", "section": "Login", "label": "Admin",
                                 "type": "widget", "widget": "admin_pw", "api_only": True})
        self.assertEqual(problems(add), [])

    def test_group_must_be_one_of_five(self):
        out = problems(lambda d: d["setting"][0].update(group="misc"))
        self.assertTrue(any("callsign: group 'misc'" in p and "station" in p and "network" in p for p in out), out)

    def test_choice_needs_choices(self):
        out = problems(lambda d: d["setting"][2].pop("choices"))
        self.assertIn("theme_id: a choice needs choices", out)

    def test_unknown_option_id(self):
        out = problems(lambda d: d["setting"][1].update(option="SPACESHIP"))
        self.assertIn("apikey: option 'SPACESHIP' is not a features.toml [[option]]", out)

    def test_unknown_option_on_a_choice(self):
        out = problems(lambda d: d["setting"][2]["choices"][0].update(option="NOPE"))
        self.assertIn("theme_id: option 'NOPE' is not a features.toml [[option]]", out)

    def test_duplicate_key(self):
        out = problems(lambda d: d["setting"].append(copy.deepcopy(d["setting"][0])))
        self.assertIn("callsign: listed twice", out)

    def test_unknown_type(self):
        out = problems(lambda d: d["setting"][0].update(type="slider"))
        self.assertTrue(any(p.startswith("callsign: type 'slider'") for p in out), out)

    def test_part_of_must_name_an_entry(self):
        out = problems(lambda d: d["setting"][0].update(part_of="ghost"))
        self.assertIn("callsign: part_of 'ghost' is not an entry", out)

    def test_widget_needs_a_name(self):
        out = problems(lambda d: d["setting"][0].update(type="widget"))
        self.assertIn("callsign: a widget needs widget = \"<name>\"", out)

    def test_secret_never_has_a_default(self):
        out = problems(lambda d: d["setting"][1].update(default="abc"))
        self.assertIn("apikey: a secret has no default", out)

    def test_need_one_only_on_bits(self):
        out = problems(lambda d: d["setting"][0].update(need_one=True))
        self.assertIn("callsign: need_one is for bits", out)

    def test_panel_group_checked(self):
        out = problems(lambda d: d["panel"][0].update(group="garage"))
        self.assertTrue(any("board: group 'garage'" in p for p in out), out)


class Build(unittest.TestCase):
    def test_build_orders_by_group_then_file_order(self):
        out = gen_console.settings_data(copy.deepcopy(BASE))
        self.assertEqual([s["key"] for s in out["settings"]], ["callsign", "theme_id", "apikey"])
        self.assertEqual([g["id"] for g in out["groups"]], list(gen_console.GROUPS))
        # The Settings page's order (owner 2026-12-11: Network after Station).
        self.assertEqual(list(gen_console.GROUPS), ["station", "network", "screen", "services", "hardware"])

    def test_build_keeps_only_console_fields(self):
        out = gen_console.settings_data(copy.deepcopy(BASE))
        self.assertEqual(out["settings"][2]["option"], "OPENWEATHER")
        self.assertEqual(out["panels"][0]["id"], "board")

    def test_field_kinds_reach_the_console(self):
        # BOOL fields take only true/false (config_json.cpp): the console sends the JSON type the firmware reads.
        out = gen_console.settings_data(copy.deepcopy(BASE), {"callsign": "str", "theme_id": "num"})
        self.assertEqual(out["settings"][0]["json"], "str")
        self.assertEqual(out["settings"][1]["json"], "num")

    def test_repository_kinds(self):
        kinds = gen_console.field_kinds()
        got = (kinds["aprs_en"], kinds["lat"], kinds["callsign"], kinds["apikey"])
        self.assertEqual(got, ("bool", "num", "str", "str"))
        self.assertEqual(kinds["brightness"], "int")  # U8: the firmware reads whole numbers only

    def test_editions_with_their_options(self):
        e = {x["id"]: x for x in gen_console.build()["editions"]}
        self.assertEqual(e["mini"]["name"], "Mini")
        self.assertNotIn("SATELLITES", e["mini"]["options"])
        self.assertIn("SATELLITES", e["shack"]["options"])
        self.assertIn("SD", e["portable"]["options"])
        self.assertTrue(e["portable"]["purpose"])
        self.assertIn("PSK", gen_console.build()["option_names"])

    def test_profile_limit_from_profile_cap(self):
        self.assertEqual(gen_console.build()["profiles_max"], 6)
        self.assertEqual(gen_console.build()["fs_size"], 0x30000)  # partitions.csv: the file system

    def test_repository_build_has_every_key(self):
        data = gen_console.build()
        keys = {s["key"] for s in data["settings"]}
        self.assertTrue(set(gen_console.firmware_keys()) <= keys)


FEATURES = {
    "option": [{"id": "PSK", "name": "PSK", "editions": ["standard", "full"]}],
    "screen": [{"name": "Dashboard"}, {"name": "PSK"}],
    "menu": [
        {"short": "Dashboard", "dest": "DEST_DASHBOARD", "screen": "Dashboard"},
        {"short": "PSK", "dest": "DEST_PSK", "screen": "PSK", "option": "PSK"},
    ],
    "console": {"common": ["callsign"]},
    "credits": {"intro": "QRPickle, MIT."},
}


def menu_problems(change=None):
    f = copy.deepcopy(FEATURES)
    if change:
        change(f)
    return gen_console.menu_problems(f, {s["key"] for s in BASE["setting"]})


class Menu(unittest.TestCase):
    def test_base_is_valid(self):
        self.assertEqual(menu_problems(), [])

    def test_short_names_are_unique(self):
        out = menu_problems(lambda f: f["menu"][1].update(short="Dashboard"))
        self.assertIn("menu: short name 'Dashboard' twice", out)

    def test_short_names_fit_the_menu(self):
        out = menu_problems(lambda f: f["menu"][1].update(short="Pskreporter12"))
        self.assertIn("menu: short name 'Pskreporter12' is longer than 12 characters", out)

    def test_menu_screen_must_exist(self):
        out = menu_problems(lambda f: f["menu"][1].update(screen="Ghost"))
        self.assertIn("menu: 'PSK' names screen 'Ghost', not a [[screen]]", out)

    def test_unknown_option(self):
        out = menu_problems(lambda f: f["menu"][1].update(option="NOPE"))
        self.assertIn("menu: 'PSK' option 'NOPE' is not a features.toml [[option]]", out)

    def test_common_keys_exist(self):
        out = menu_problems(lambda f: f["console"]["common"].append("ghost"))
        self.assertIn("common: 'ghost' is not in docs/settings.toml", out)

    def test_menu_entry_fields_are_known(self):
        # A key after the last [[menu]] belongs to that entry in TOML (common = [...] once landed there).
        out = menu_problems(lambda f: f["menu"][1].update(common=["callsign"]))
        self.assertIn("menu: 'PSK' has unknown field 'common'", out)

    def test_repository_common_list_is_read(self):
        self.assertIn("callsign", gen_console.build()["common"])

    def test_header_wraps_options(self):
        h = gen_console.menu_header(copy.deepcopy(FEATURES))
        self.assertIn('{"Dashboard", DEST_DASHBOARD},', h)
        self.assertIn('#if QRP_HAS(PSK)\n        {"PSK", DEST_PSK},\n#endif', h)

    def test_menu_data_for_the_console(self):
        m = gen_console.menu_data(copy.deepcopy(FEATURES))
        self.assertEqual(m[1], {"short": "PSK", "screen": "PSK", "option": "PSK"})

    def test_repository_header_is_current(self):
        self.assertEqual([e for e in gen_console.run(check=True) if "menu_gen.h" in e], [])


class Credits(unittest.TestCase):
    NOTICES = """## In the firmware

| Component | Licence | Copyright |
|---|---|---|
| **LVGL** 9 | MIT | © LVGL Kft |
| Solar-terrestrial data (fetched at run time) | Free use | HAMQSL.com |
| Atkinson Hyperlegible font | SIL OFL 1.1 | © Braille Institute |

## Elsewhere
"""

    def test_credits_sorted_into_kinds(self):
        c = gen_console.credits_data(self.NOTICES, {"credits": {"intro": "QRPickle, MIT."}})
        self.assertEqual(c["intro"], "QRPickle, MIT.")
        self.assertEqual([r["name"] for r in c["data"]], ["Solar-terrestrial data (fetched at run time)"])
        self.assertEqual([r["name"] for r in c["fonts_images"]], ["Atkinson Hyperlegible font"])
        self.assertEqual(c["software"][0], {"name": "LVGL 9", "licence": "MIT", "holder": "© LVGL Kft"})


if __name__ == "__main__":
    unittest.main()
