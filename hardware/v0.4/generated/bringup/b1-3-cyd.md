<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-3-cyd: The battery feeds the CYD through P5

![The battery feeds the CYD through P5](b1-3-cyd.svg)

Schematic, power: [b1-3-cyd-power.svg](b1-3-cyd-power.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button, lugs moulded + and − (on only when latched in): station on/off |  |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger |  |
| CYD | CYD display: the ESP32 board with the screen; runs QRPickle | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.BAT+` | J1: JST-SM plug pair (red wire) | battery + |  |
| 2 | `BAT.-` | `CHG.BAT-` | J1: JST-SM plug pair (black wire) | GND |  |
| 3 | `CHG.VOUT+` | `SW1.+` | J2: JST-SM plug pair (red wire) | charger output 5.4 V |  |
| 4 | `CHG.VOUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM plug pair (black wire) | GND |  |
| 5 | `SW1.-` | `D1.A` | WSW: no wire: D1's anode leg soldered straight onto the lug | charger output 5.4 V |  |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half a jumper, soldered on (white wire) | 5 V bus |  |
| 7 | `CYD.P5.VIN` | hole **TP29** (5 V rail, left half) | P5C: 1.25 mm cable, berg pin on the end (yellow wire) | 5 V bus | **new** |
| 8 | `CYD.P5.GND` | hole **TN28** (GND rail, left half) | P5C: 1.25 mm cable, berg pin on the end (black wire) | GND | **new** |

Taped off, off the board: `CYD.P5.TX` (blue wire), `CYD.P5.RX` (red wire)

Probe pins (spare berg pins, only to measure on): **TP25**, **TN11**

Not used at this step (nothing goes on these pins yet): `CYD.CN1.3V3`, `CYD.CN1.IO27`, `CYD.CN1.IO22`, `CYD.CN1.GND`, `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.IO35`, `CYD.P3.GND`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG VOUT+ straight to the switch.
