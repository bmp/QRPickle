<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-2-switch: Switch and diode to the 5 V rail

![Switch and diode to the 5 V rail](b1-2-switch.svg)

| # | From | To | Stands for | Net |
|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.B+` | J1: JST-SM 2-pin plug pair | battery + |
| 2 | `BAT.-` | `CHG.B-` | J1: JST-SM 2-pin plug pair | GND |
| 3 | `CHG.OUT+` | `SW1.COM` | J2: JST-SM 2-pin plug pair | charger output 5.4 V |
| 4 | `CHG.OUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM 2-pin plug pair | GND |
| 5 | `SW1.NO` | `D1.A` | WSW: soldered lead inside the switch assembly | charger output 5.4 V |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half of a F-F jumper soldered to D1's cathode | 5 V bus |

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG OUT+ straight to the switch.
