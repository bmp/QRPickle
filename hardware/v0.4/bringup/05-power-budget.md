# 5. Power budget: what the station draws and how it charges

With every module plugged in, this page measures the current the station takes from the battery in each
state it can be in, and what the charger puts back. The results replace the assumed values in
[`../station.yaml`](../station.yaml): the CYD's `load_ma`, the boost's efficiency and the charger's.

Do it after the last module page, with the station as it will be used: every module that is fitted so far
plugged in, the Portable edition on the CYD, the battery full (1.4e) and the INA219 adapter in J1 (1.5).

## Photos needed

None: this page adds no part and changes no wire.

## What measures what

| Where | With | Shows |
|---|---|---|
| The battery's + wire | the INA219: the **BATTERY** box (Menu → System) and `tools/battery_log.py` | battery volts and mA: **+** = the battery feeds the station, **−** = it charges |
| Wall charger → the charger module's USB-C | the USB meter | what comes in from the wall: V, A, W |
| The CYD's 5 V supply | multimeter, DC volts, as in 1.4a: spare pin in TP25 (red), TN11 (black) | that the CYD gets at least 4.5 V (4.6 V or more on the battery is normal) |
| A restart | uptime in the web console, or `uptime_s` falling in the log | |

## Logging

The CYD answers `/api/status` with the battery's last reading (taken every 2 s). Claude runs the logger on
the computer, one label per state, all into one file:

```
QRP_ADMIN_PW=... python3 -I tools/battery_log.py --ip <ip> --out power.csv --state "2"
```

Ctrl+C ends a state; run it again with the next label. Rows 1 to 9 take 2 minutes each, after the
state has settled for a minute. Without the computer, read the BATTERY box and note it.

## Readings

Rows 1 to 9: switch **on**, the CYD's USB unplugged. Rows 10 and 11: switch **off**, the CYD on its own
USB (never both: the Safety rules), so it can still read the INA219.

| # | State | How to set it | Battery V | Battery mA | USB meter V / A / W | 5 V rail | Restarted? |
|---|---|---|---|---|---|---|---|
| 1 | Starting | Switch on; the highest in the first 30 s (2 s readings miss short peaks) | | | – | | – |
| 2 | Dashboard, full backlight, WiFi on | Brightness to full | | | – | | |
| 3 | The same, backlight half | | | | – | | |
| 4 | The same, backlight lowest | | | | – | | |
| 5 | Screen asleep | Wait for the screen to sleep | | | – | | |
| 6 | GPS searching | Indoors, just after start | | | – | | |
| 7 | GPS with a fix | Outdoors | | | – | | |
| 8 | WiFi lost | Hotspot off for 2 minutes | | | – | | |
| 9 | Running and charging | Plug the wall charger (through the USB meter) in while on (only if 1.4e step 6 passed) | | (−) | | | |
| 10 | Off, charging | Switch off, CYD on USB; wall charger in | | (−) | | – | – |
| 11 | Off, nothing plugged in | Switch off, CYD on USB; wall charger out | | | – | – | – |
| 12 | Full run-down | Charged full, then state 2 until the station stops | start / end | average | – | | time it ran |

Row 12 runs for hours: do it last, once nothing on the station changes any more.

## Worked out from the readings

- **Power from the battery** (rows 1 to 8) = battery V × mA.
- **Runtime** in a state ≈ 2500 mAh × 0.8 ÷ its mA (0.8: assumed usable part, until row 12 measures it).
- **Charger efficiency** (row 10) = battery V × −mA ÷ the USB meter's W. Replaces the assumed 0.9.
- **Charging while running** (row 9): a battery mA above 0 means the station drains the battery even with
  the charger plugged in.
- **Battery leakage** (row 11): with the station off, what the charger module still takes.
- **Real capacity** (row 12): average mA × hours.
