"""Tests for the v0.4 hardware description and its checks (hardware/v0.4/station.yaml, scripts/hw/).

Each rule is tested twice: the real design passes, and a copy broken on purpose fails with that
rule's message. Run: python3 -m unittest scripts/test_hardware.py
"""
import copy
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "hw"))
import check_hardware  # noqa: E402
import draw_schematic  # noqa: E402
import gen_hardware  # noqa: E402
import hwlib  # noqa: E402
import sim_hardware  # noqa: E402

STATION = os.path.join(HERE, "..", "hardware", "v0.4", "station.yaml")


def raw():
    return copy.deepcopy(hwlib.read_yaml(STATION))


def errors_for(data, rule):
    design = hwlib.build(data)
    return [e for e in getattr(check_hardware, rule)(design)]


class LoaderTest(unittest.TestCase):
    def test_real_design_loads(self):
        d = hwlib.load(STATION)
        self.assertIn("GPS", d.modules)
        self.assertIn("CYD.P3.IO35", d.signal_pins("GPS.TX"))  # through R3
        self.assertNotEqual(d.net_of("GPS.TX"), d.net_of("CYD.P3.IO35"))

    def test_grounds_are_one_net(self):
        d = hwlib.load(STATION)
        gnd = d.net_of("CYD.P5.GND")
        for pin in ("GPS.GND", "RTC.GND", "BME.GND", "INA.GND", "BAT.-", "CHG.VOUT-", "BUSI.GND.4"):
            self.assertEqual(d.net_of(pin), gnd, pin)

    def test_unknown_pin_in_cable_is_rejected(self):
        data = raw()
        data["cables"]["P3C"]["wires"][0] = ["GPS.TX", "CYD.P3.IO53"]
        with self.assertRaisesRegex(hwlib.HwError, "CYD.P3.IO53"):
            hwlib.build(data)

    def test_rating_without_source_is_rejected(self):
        data = raw()
        del data["modules"]["GPS"]["supply"]["source"]
        with self.assertRaisesRegex(hwlib.HwError, "GPS.*source"):
            hwlib.build(data)

    def test_cable_without_rating_source_is_rejected(self):
        data = raw()
        del data["cables"]["J1"]["rating_source"]
        with self.assertRaisesRegex(hwlib.HwError, "J1.*source"):
            hwlib.build(data)

    def test_unknown_part_is_rejected(self):
        data = raw()
        data["cables"]["GPSP"]["part"] = "JFX"
        with self.assertRaisesRegex(hwlib.HwError, "JFX"):
            hwlib.build(data)


class RulesTest(unittest.TestCase):
    def test_real_design_passes_every_rule(self):
        self.assertEqual(check_hardware.check(hwlib.load(STATION)), [])

    def test_rule5_capacitor_voltage(self):
        data = raw()
        data["modules"]["C1"]["rating"]["v"] = 4
        self.assertTrue(any("C1" in e for e in errors_for(data, "rule5_voltage")))

    def test_planned_parts_are_reported(self):
        self.assertEqual(check_hardware.planned_parts(hwlib.load(STATION)),
                         ["KAPTON", "L1PART", "CAP100U", "CAP104", "TOROID", "CUTAPE"])

    def test_rule1_more_than_ordered(self):
        data = raw()
        data["cables"]["P3C"]["count"] = 2  # P5C + 2 = 3 PICO cables, 2 ordered
        self.assertTrue(any("PICO" in e for e in errors_for(data, "rule1_parts")))

    def test_rule2_reserved_pin_wired(self):
        data = raw()
        data["cables"]["P3C"]["wires"][0] = ["GPS.TX", "CYD.P3.IO21"]
        self.assertTrue(any("IO21" in e for e in errors_for(data, "rule2_pins")))

    def test_rule2_two_drivers(self):
        data = raw()
        data["cables"]["GPSP"]["wires"].append(["BUSI.3V3.4", "BUSP.5V.4"])  # 3.3 V rail onto 5 V
        self.assertTrue(errors_for(data, "rule2_pins"))

    def test_rule3_gps_rx_driven(self):
        data = raw()
        data["cables"]["P3C"]["wires"].append(["CYD.P3.IO35", "GPS.RX"])
        self.assertTrue(any("GPS.RX" in e for e in errors_for(data, "rule3_uart")))

    def test_rule3_tx_not_received(self):
        data = raw()
        del data["cables"]["P3C"]
        self.assertTrue(any("GPS.TX" in e for e in errors_for(data, "rule3_uart")))

    def test_rule4_address_clash(self):
        data = raw()
        data["modules"]["INA"]["i2c"] = [0x68]
        self.assertTrue(any("0x68" in e for e in errors_for(data, "rule4_i2c")))

    def test_rule4_level_mismatch(self):
        data = raw()
        data["modules"]["BME"]["pins"]["SDA"]["level_v"] = 5.0
        self.assertTrue(any("BME.SDA" in e for e in errors_for(data, "rule4_i2c")))

    def test_rule5_bme_on_5v(self):
        data = raw()
        data["cables"]["BMEW"]["wires"][0] = ["BUSP.5V.4", "BME.VIN"]
        self.assertTrue(any("BME" in e for e in errors_for(data, "rule5_voltage")))

    def test_rule5_rtc_on_5v(self):
        data = raw()
        data["cables"]["RTCW"]["wires"][0] = ["BUSP.5V.4", "RTC.VCC"]
        self.assertTrue(any("RTC" in e for e in errors_for(data, "rule5_voltage")))

    def test_rule5_unpowered_module(self):
        data = raw()
        data["cables"]["GPSP"]["wires"] = [["BUSP.GND.3", "GPS.GND"]]
        self.assertTrue(any("GPS" in e for e in errors_for(data, "rule5_voltage")))

    def test_rule6_cn1_overloaded(self):
        data = raw()
        data["modules"]["BME"]["load_ma"]["max"] = 80
        self.assertTrue(any("CN1.3V3" in e for e in errors_for(data, "rule6_current")))

    def test_rule6_boost_overloaded(self):
        data = raw()
        data["modules"]["CYD"]["load_ma"]["max"] = 900
        self.assertTrue(any("CHG" in e for e in errors_for(data, "rule6_current")))

    def test_rule6_thin_wire(self):
        data = raw()
        data["cables"]["P5C"]["rating_a"] = 0.3
        self.assertTrue(any("P5C" in e for e in errors_for(data, "rule6_current")))

    def test_rule7_no_ground(self):
        data = raw()
        data["cables"]["GPSP"]["wires"] = [["BUSP.5V.3", "GPS.VCC"]]
        self.assertTrue(any("GPS" in e for e in errors_for(data, "rule7_ground")))

    def test_rule9_assumed_without_arrival_check(self):
        data = raw()
        del data["modules"]["GPS"]["arrival"]
        self.assertTrue(any("GPS" in e for e in errors_for(data, "rule9_sources")))


class ShoppingListTest(unittest.TestCase):
    def test_tags(self):
        d = hwlib.load(STATION)
        text = "Step 1: plug [J1] in. Step 2: [XYZ] then [P5C]."
        errs = check_hardware.check_steps(d, text)
        self.assertTrue(any("XYZ" in e for e in errs))
        self.assertTrue(any("J2" in e for e in errs))  # a cable no step mentions
        self.assertFalse(any("P5C" in e and "unknown" in e for e in errs))


class GeneratorTest(unittest.TestCase):
    def test_parts_table(self):
        d = hwlib.load(STATION)
        md = gen_hardware.parts_md(d)
        self.assertIn("| PICO |", md)
        self.assertIn("| 2 | - | 2 | 0 |", md.split("| PICO |")[1].split("\n")[0])
        self.assertIn("| 0 | 2 | 1 | 1 |", md.split("| L1PART |")[1].split("\n")[0])  # planned

    def test_pin_header(self):
        h = gen_hardware.pins_h(hwlib.load(STATION))
        for line in ("#define HW_GPS_RX_PIN 35", "#define HW_I2C_SDA 27", "#define HW_I2C_SCL 22",
                     "#define HW_ADDR_INA219 0x40", "#define HW_ADDR_DS3231 0x68"):
            self.assertIn(line, h)

    def test_schematics_draw_exactly_the_yaml_wires(self):
        d = hwlib.load(STATION)
        all_drawn = set()
        for name in d.data["diagrams"]:
            svg, drawn, wires = draw_schematic.draw(d, name)
            self.assertEqual(drawn, wires, name)
            self.assertIn("<svg", svg)
            all_drawn |= drawn
        self.assertEqual({c for _, _, c in all_drawn}, set(d.cables))
        # The INA219 sits in the battery's + lead: J1's + goes to VIN+, the adapter's to the charger.
        self.assertIn(("BAT.+", "INA.VIN+", "J1"), all_drawn)
        self.assertIn(("INA.VIN-", "CHG.BAT+", "INAB"), all_drawn)

    def test_block_diagram_draws_every_cable_between_parts(self):
        import draw_blocks  # noqa: E402
        d = hwlib.load(STATION)
        svg, drawn = draw_blocks.draw(d)
        self.assertIn("<svg", svg)
        self.assertEqual(drawn, set(draw_blocks.links(d)))
        cables = {c for _, _, c in drawn}
        # Ground-only links and wires inside one box (the filter's capacitors, GPS TX to R3) add no line;
        # every other cable does.
        self.assertEqual(set(d.cables) - cables, {"WC1", "WC2", "GPST"})
        self.assertIn(("BAT", "INA", "J1"), drawn)
        self.assertIn(("INA", "CHG", "INAB"), drawn)
        self.assertNotIn(("BAT", "CHG", "J1"), drawn)  # J1's − is ground: not drawn

    def test_wokwi_diagram_follows_the_nets(self):
        import gen_wokwi  # noqa: E402
        conns = {(a, b) for a, b, _, _ in gen_wokwi.diagram(hwlib.load(STATION))["connections"]}
        for want in (("esp:IO35", "GPS:TX"), ("esp:IO27", "RTC:SDA"), ("esp:IO22", "BME:SCL"),
                     ("esp:3.3V", "INA:VCC"), ("esp:VIN", "GPS:VCC")):
            self.assertIn(want, conns)
        self.assertFalse(any(b == "GPS:RX" for _, b in conns))  # the GPS's RX stays open

    def test_tx_reaches_io35_only_through_r3(self):
        # R3 (series) passes the GPS's TX on to IO35; without the flag, TX goes nowhere and IO35 floats.
        self.assertEqual(errors_for(raw(), "rule3_uart"), [])
        data = raw()
        del data["modules"]["R3"]["series"]
        self.assertTrue(any("GPS.TX" in e for e in errors_for(data, "rule3_uart")))
        self.assertTrue(any("IO35" in e and "floating" in e for e in errors_for(data, "rule2_pins")))

    def test_rule8_cable_in_no_diagram(self):
        data = raw()
        data["diagrams"]["power"]["cables"].remove("INAB")
        self.assertTrue(any("INAB" in e for e in errors_for(data, "rule8_diagrams")))

    def test_check_mode_reports_stale_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "parts.md")
            with open(path, "w") as f:
                f.write("old\n")
            self.assertEqual(gen_hardware.write_or_check(path, "new\n", check=True), [path])


class SimTest(unittest.TestCase):
    def test_wire_resistance(self):
        d = hwlib.load(STATION)
        # 70 mm of 28 AWG as built (2026-12-23), there and back: 2 x 0.07 m x 0.2129 Ohm/m
        self.assertAlmostEqual(sim_hardware.loop_ohm(d, "P5C"), 0.0298, places=3)

    def test_parse_ngspice_print(self):
        out = "Index   v(vin)\n0\t4.712000e+00\n"
        self.assertAlmostEqual(sim_hardware.parse_values(out)["v(vin)"], 4.712)

    def test_ina_shunt_passes_as_designed(self):
        results = sim_hardware.run_all(hwlib.load(STATION), only=["ina_shunt"])
        self.assertEqual(len(results), 4)
        self.assertTrue(all(r.ok for r in results), [r.detail for r in results])

    def test_ina_shunt_out_of_range_fails(self):
        # The firmware's old PGA /4 (+-160 mV = 1.6 A) can't read a flat cell charging at the 1.1 A input limit.
        data = raw()
        data["modules"]["INA"]["rating"]["range_a"] = 1.6
        results = sim_hardware.run_all(hwlib.build(data), only=["ina_shunt"])
        self.assertFalse(next(r for r in results if "range" in r.name).ok)

    def test_ina_shunt_lossy_lead_fails(self):
        # A 0.5 Ohm lead (a thin or long adapter) leaves usable charge in the cell when the charger stops.
        data = raw()
        data["modules"]["INA"]["rating"]["ohm"] = 0.5
        results = sim_hardware.run_all(hwlib.build(data), only=["ina_shunt"])
        self.assertFalse(next(r for r in results if "cut-off" in r.name).ok)

    def test_ina_on_the_battery_lead(self):
        d = hwlib.load(STATION)
        # VIN+ and VIN- are one net through the shunt, on the battery's +: BAT.+ to CHG.BAT+.
        self.assertEqual(d.net_of("INA.VIN+"), "VBAT")
        self.assertEqual(d.net_of("CHG.BAT+"), "VBAT")
        self.assertNotIn("R2", d.modules)

    @unittest.skipUnless(shutil.which("ngspice"), "ngspice not installed (use scripts/dev.sh hw)")
    def test_rtc_resistor_left_in_fails(self):
        # Pins the current direction: a part-used CR2032 below 3.3 V must show charge current.
        data = raw()
        data["modules"]["RTC"]["charge_path"]["state"] = "fitted"
        results = sim_hardware.run_all(hwlib.build(data), only=["rtc_charge"])
        self.assertTrue(any(not r.ok for r in results))

    @unittest.skipUnless(shutil.which("ngspice"), "ngspice not installed (use scripts/dev.sh hw)")
    def test_boost_at_old_setting_fails(self):
        # 5.2 V sagging to 5.0 V leaves the CYD below 4.5 V after D1 (found 2026-11-12).
        data = raw()
        data["modules"]["CHG"]["boost"].update(v_out=5.2, v_out_min=5.0)
        results = sim_hardware.run_all(hwlib.build(data), only=["power_path"])
        self.assertTrue(any(not r.ok for r in results))

    @unittest.skipUnless(shutil.which("ngspice"), "ngspice not installed (use scripts/dev.sh hw)")
    def test_rf_filter_with_lossy_inductor_fails(self):
        # Robu's 6x8 mm 1 A choke (~0.2 Ohm) left 11 mV; 0.4 Ohm takes the CYD below 4.5 V at the sag
        # (0.3 Ohm did with the 300 mm P5 cable; the 70 mm one as built leaves more margin).
        data = raw()
        data["modules"]["L1"]["rating"]["ohm"] = 0.4
        results = sim_hardware.run_all(hwlib.build(data), only=["rf_filter", "power_path"])
        self.assertTrue(any(not r.ok for r in results))

    @unittest.skipUnless(shutil.which("ngspice"), "ngspice not installed (use scripts/dev.sh hw)")
    def test_weak_design_fails(self):
        data = raw()
        data["cables"]["P5C"]["awg"] = 28
        data["cables"]["P5C"]["length_mm"] = 3000
        results = sim_hardware.run_all(hwlib.build(data), only=["power_path"])
        self.assertTrue(any(not r.ok for r in results))


if __name__ == "__main__":
    unittest.main()
