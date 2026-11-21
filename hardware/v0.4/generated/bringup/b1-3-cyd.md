<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-3-cyd: The battery feeds the CYD through P1

![The battery feeds the CYD through P1](b1-3-cyd.svg)

Schematic, power: [b1-3-cyd-power.svg](b1-3-cyd-power.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button: station on/off |  |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger |  |
| CYD | CYD display: the ESP32 board with the screen; runs QRPickle | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.B+` | J1: JST-SM plug pair | battery + |  |
| 2 | `BAT.-` | `CHG.B-` | J1: JST-SM plug pair | GND |  |
| 3 | `CHG.OUT+` | `SW1.COM` | J2: JST-SM plug pair | charger output 5.4 V |  |
| 4 | `CHG.OUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM plug pair | GND |  |
| 5 | `SW1.NO` | `D1.A` | WSW: soldered | charger output 5.4 V |  |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half an F-F jumper, soldered on | 5 V bus |  |
| 7 | `CYD.P1.VIN` | hole **TP29** (5 V rail, left half) | P1C: 1.25 mm cable, berg pin on the end | 5 V bus | **new** |
| 8 | `CYD.P1.GND` | hole **TN30** (GND rail, left half) | P1C: 1.25 mm cable, berg pin on the end | GND | **new** |

Not connected at this step (cover bare cable ends, don't cut them): `CYD.P1.TX`, `CYD.P1.RX`, `CYD.CN1.3V3`, `CYD.CN1.IO27`, `CYD.CN1.IO22`, `CYD.CN1.GND`, `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.IO35`, `CYD.P3.GND`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG OUT+ straight to the switch.
