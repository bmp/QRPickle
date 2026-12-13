#!/usr/bin/env python3
"""Electrical simulations of the v0.4 station (ngspice + Python), values from station.yaml.

    python3 scripts/hw/sim_hardware.py      exit 1 if a case fails; prints every result

Cases (pass conditions from the design spec):
  power_path    battery, full load: CYD input and GPS supply within their ranges after D1 and wires
  usb_backfeed  USB plugged in with the battery on (or off): current back into the boost <= 100 uA
  rtc_charge    ZS-042 charge path into the CR2032: <= 1 uA as built (fitted: reported, must be removed)
  ina_shunt     INA219 in the battery + lead: current in range, shunt heat, cell left at cut-off, charge end
  rf_filter     the LC filter on the boost output: CYD input still >= its minimum; noise attenuation
  runtime       battery hours at typical and maximum load (reported)
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_hardware  # noqa: E402
import hwlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HW = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "v0.4"))
SIM = os.path.join(HW, "sim")

# Assumed where no datasheet gives a value (each one is reported in the output).
EMPTY_V = 3.27              # the battery level's 0 % point (src/hw/battery_model.h CURVE[0])
FULL_MIN_V = 4.15           # "charged full" in guide 1.4e step 5; 95 % on the same curve
CELL_MAX_REVERSE_UA = 1.0   # limit for current into a primary lithium coin cell (spec)


@dataclass
class Result:
    name: str
    ok: bool
    detail: str


def wire_ohm(d, cid):
    """One conductor of cable `cid`."""
    c = d.cables[cid]
    return c["length_mm"] / 1000 * d.awg_ohm(c["awg"])


def loop_ohm(d, cid):
    """There and back: two conductors of cable `cid`."""
    return 2 * wire_ohm(d, cid)


def parse_values(out):
    """Values printed by ngspice: `name = 1.2e+00` lines or an `Index name` table."""
    vals = {}
    for m in re.finditer(r"^\s*([\w()+\-]+)\s*=\s*([-+0-9.eE]+)\s*$", out, re.M):
        vals[m.group(1)] = float(m.group(2))
    lines = out.splitlines()
    for i, line in enumerate(lines):
        cols = line.split()
        if len(cols) >= 2 and cols[0] == "Index":
            for row in lines[i + 1:]:
                parts = row.split()
                if len(parts) == len(cols) and parts[0].isdigit():
                    for name, val in zip(cols[1:], parts[1:], strict=True):
                        vals[name] = float(val)
    return vals


def ngspice(template, values):
    with open(os.path.join(SIM, template), encoding="utf-8") as f:
        netlist = f.read().format_map(values)
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copy(os.path.join(SIM, "models.inc"), tmp)
        path = os.path.join(tmp, template.replace(".in", ""))
        with open(path, "w", encoding="utf-8") as f:
            f.write(netlist)
        run = subprocess.run(["ngspice", "-b", path], capture_output=True, text=True, cwd=tmp, timeout=60)
    vals = parse_values(run.stdout)
    if run.returncode != 0 or not vals:
        raise hwlib.HwError(f"ngspice failed on {template}: {run.stdout[-400:]} {run.stderr[-400:]}")
    return vals


def _path_values(d, v_boost):
    sw = d.modules["SW1"]["rating"]["ohm"]
    return {
        "v_boost": v_boost, "r_l1": d.modules["L1"]["rating"]["ohm"] + wire_ohm(d, "WL1"),
        "r_j2": wire_ohm(d, "J2"), "r_sw": sw, "r_wsw": wire_ohm(d, "WSW"),
        "r_wd1": wire_ohm(d, "WD1"), "r_p5c": wire_ohm(d, "P5C"), "r_gpsp": wire_ohm(d, "GPSP"),
        "i_cyd": d.modules["CYD"]["load_ma"]["max"] / 1000, "i_gps": d.modules["GPS"]["load_ma"]["max"] / 1000,
    }


def power_path(d):
    out = []
    boost = d.modules["CHG"]["boost"]
    cyd, gps = d.modules["CYD"]["supply"], d.modules["GPS"]["supply"]
    bus = d.named["BUS5V"]
    for label, v in (("set", boost["v_out"]), ("sagging", boost["v_out_min"])):
        r = ngspice("power_path.cir.in", _path_values(d, v))
        ok = (r["v_cyd"] >= cyd["min_v"] and gps["min_v"] <= r["v_gps"] <= gps["max_v"]
              and r["v_bus"] >= bus["min_v"])
        out.append(Result(f"power_path ({label} {v} V)", ok,
                          f"CYD VIN {r['v_cyd']:.3f} V (needs >= {cyd['min_v']}), GPS {r['v_gps']:.3f} V, "
                          f"bus {r['v_bus']:.3f} V (promised >= {bus['min_v']}), D1 drop {r['v_d1']:.3f} V"))
    # Light load (screen asleep): the bus must not rise above what the CYD and the bus promise.
    light = dict(_path_values(d, boost["v_out"]), i_cyd=0.05, i_gps=0.035)
    r = ngspice("power_path.cir.in", light)
    ok = r["v_cyd"] <= cyd["max_v"] and r["v_bus"] <= bus["max_v"] and r["v_gps"] <= gps["max_v"]
    out.append(Result(f"power_path (light load, {boost['v_out']} V)", ok,
                      f"CYD VIN {r['v_cyd']:.3f} V (max {cyd['max_v']}), bus {r['v_bus']:.3f} V "
                      f"(promised <= {bus['max_v']}), GPS {r['v_gps']:.3f} V (max {gps['max_v']})"))
    return out


def usb_backfeed(d):
    out = []
    vals = _path_values(d, d.modules["CHG"]["boost"]["v_out"])
    for label, v_usb, v_boost in (("USB 5.25 V, battery on", 5.25, vals["v_boost"]),
                                  ("USB 5.25 V, boost off", 5.25, 0.0)):
        r = ngspice("usb_backfeed.cir.in", dict(vals, v_usb=v_usb, v_boost=v_boost))
        back_ua = max(r["i_back"], 0) * 1e6
        out.append(Result(f"usb_backfeed ({label})", back_ua <= 100,
                          f"current back into the boost {back_ua:.1f} uA (limit 100 uA)"))
    return out


def rtc_charge(d):
    out = []
    path = d.modules["RTC"]["charge_path"]
    v3 = d.named["V3V3"]
    worst = 0.0
    for v_cell in (2.7, 3.0, 3.2):
        for v_cc in (v3["min_v"], v3["max_v"]):
            r = ngspice("rtc_charge.cir.in", {"v_cc": v_cc, "r_chg": path["r_ohm"], "v_cell": v_cell})
            worst = max(worst, r["i_cell"] * 1e6)
    if path["state"] == "removed":
        out.append(Result("rtc_charge (as built: resistor removed)", True, "no charge path, 0 uA into the cell"))
        out.append(Result("rtc_charge (if the resistor were left in)", True,
                          f"up to {worst:.1f} uA into a part-used cell at {v3['min_v']}-{v3['max_v']} V "
                          f"(limit {CELL_MAX_REVERSE_UA} uA): this is why it is removed"))
    else:
        out.append(Result("rtc_charge (resistor fitted)", worst <= CELL_MAX_REVERSE_UA,
                          f"up to {worst:.1f} uA into the cell (limit {CELL_MAX_REVERSE_UA} uA)"))
    return out


def ina_shunt(d):
    """The INA219 in the battery's + lead (INAB): what its 0.1 Ohm shunt and the adapter's wires cost."""
    ina = d.modules["INA"]["rating"]
    chg = d.modules["CHG"]
    bat = d.modules["BAT"]["battery"]
    # The loop the charger sees between its BAT+ and BAT- pads: J1's and the adapter's wires there and back,
    # the shunt, four plug contacts (+ and - at the battery-adapter and adapter-charger joints) and the two
    # screw-terminal clamps in the + path.
    contacts = 4 * d.cables["INAB"]["contact_ohm"] + 2 * d.cables["INAB"]["terminal_ohm"]
    r_path = ina["ohm"] + loop_ohm(d, "INAB") + loop_ohm(d, "J1") + contacts
    i_dis = check_hardware.cable_current_a(d, "J1")  # the boost's input at the battery's lowest voltage
    ch = chg["charge"]
    i_chg = ch["in_max_a"] * ch["in_v"] * ch["efficiency"] / bat["v_min"]  # into a flat cell, at the input limit
    out = []
    worst = max(i_dis, i_chg)
    out.append(Result("ina_shunt (range)", worst <= ina["range_a"],
                      f"discharging up to {i_dis:.2f} A, charging up to {i_chg:.2f} A; INA219 range "
                      f"+-{ina['range_a']} A (shunt {worst * ina['ohm'] * 1000:.0f} mV of 320)"))
    watts = worst ** 2 * ina["ohm"]
    out.append(Result("ina_shunt (shunt heat)", watts <= ina["w"] / 2,
                      f"{watts:.2f} W in the shunt at {worst:.2f} A (limit half its {ina['w']} W rating)"))
    # Discharging: the charger stops at its input minimum, so the cell is left at that plus the loop's drop.
    drop = i_dis * r_path
    cell_at_stop = chg["supply"]["min_v"] + drop
    out.append(Result("ina_shunt (battery left at cut-off)", cell_at_stop <= EMPTY_V,
                      f"loop {r_path * 1000:.0f} mOhm drops {drop * 1000:.0f} mV at {i_dis:.2f} A: the charger stops "
                      f"with the cell at {cell_at_stop:.2f} V (must be <= {EMPTY_V} V, the battery level's 0 %; "
                      f"the charger's {chg['supply']['min_v']} V minimum is its listing's, not measured)"))
    # Charging: the charger holds 4.2 V at its pads; the cell ends that drop below once the current falls.
    end_v = ch["cell_full_v"] - ch["term_a"] * r_path
    out.append(Result("ina_shunt (charged cell)", end_v >= FULL_MIN_V,
                      f"charge ends at {end_v:.3f} V ({(ch['cell_full_v'] - end_v) * 1000:.0f} mV short of "
                      f"{ch['cell_full_v']} V at {ch['term_a']} A; must be >= {FULL_MIN_V} V, the guide's "
                      f"'charged full' reading and the battery level's 95 %)"))
    return out


def runtime(d):
    bat = d.modules["BAT"]["battery"]
    boost = d.modules["CHG"]["boost"]
    wh = bat["v_nom"] * bat["mah"] / 1000
    out = []
    for label in ("typ", "max"):
        w5 = boost["v_out"] * sum(d.modules[m]["load_ma"][label] for m in ("CYD", "GPS")) / 1000
        w3 = 3.3 * sum(d.modules[m]["load_ma"][label] for m in ("RTC", "BME", "INA")) / 1000
        hours = wh * boost["efficiency"] / (w5 + w3)
        out.append(Result(f"runtime ({label} load)", True,
                          f"{wh:.0f} Wh x {boost['efficiency']} / {w5 + w3:.2f} W = {hours:.1f} h (estimate)"))
    return out


def rf_filter(d):
    """The design's LC filter (L1, C1, C2): the CYD's voltage at the boost's worst case, noise attenuation."""
    boost = d.modules["CHG"]["boost"]
    cyd = d.modules["CYD"]["supply"]
    ind, c1, c2 = (d.modules[m]["rating"] for m in ("L1", "C1", "C2"))
    l_h = ind["uh"] * 1e-6
    c_par = 1 / ((2 * 3.141592653589793 * ind["srf_mhz"] * 1e6) ** 2 * l_h)
    vals = dict(_path_values(d, boost["v_out_min"]), l_h=l_h, r_dcr=ind["ohm"], c_par=c_par,
                c1=c1["uf"] * 1e-6, c1_esr=c1["esr_ohm"], c1_esl=c1["esl_nh"] * 1e-9,
                c2=c2["uf"] * 1e-6, c2_esr=c2["esr_ohm"], c2_esl=c2["esl_nh"] * 1e-9)
    r = ngspice("rf_filter.cir.in", vals)
    ok = r["v_cyd"] >= cyd["min_v"]
    return [Result(f"rf_filter (L1 {ind['uh']} uH {ind['ohm']} Ohm, C1 {c1['uf']} uF, C2 {c2['uf']} uF)", ok,
                   f"CYD VIN {r['v_cyd']:.3f} V at {boost['v_out_min']} V sag (needs >= {cyd['min_v']}); "
                   f"switching noise after the filter: {r['a1']:.0f} dB at 1 MHz, {r['a35']:.0f} dB at 3.5 MHz, "
                   f"{r['a7']:.0f} dB at 7 MHz, {r['a14']:.0f} dB at 14 MHz (0 dB = no filter; ideal parts, "
                   f"real HF figures are worse)")]


CASES = {"power_path": power_path, "usb_backfeed": usb_backfeed, "rtc_charge": rtc_charge,
         "ina_shunt": ina_shunt, "rf_filter": rf_filter, "runtime": runtime}


def run_all(d, only=None):
    results = []
    for name, case in CASES.items():
        if only is None or name in only:
            results += case(d)
    return results


def main():
    d = hwlib.load(os.path.join(HW, "station.yaml"))
    results = run_all(d)
    for r in results:
        print(f"{'PASS' if r.ok else 'FAIL'}  {r.name}: {r.detail}")
    failed = [r for r in results if not r.ok]
    print(f"sim_hardware: {len(failed)} failed" if failed else "sim_hardware: all cases pass")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
