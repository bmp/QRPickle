<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-2-switch: Switch and diode to the 5 V rail

![Switch and diode to the 5 V rail](b1-2-switch.svg)

Schematic, power: [b1-2-switch-power.svg](b1-2-switch-power.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button, lugs moulded + and − (on only when latched in): station on/off | **new** |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.BAT+` | J1: JST-SM plug pair (red wire) | battery + |  |
| 2 | `BAT.-` | `CHG.BAT-` | J1: JST-SM plug pair (black wire) | GND |  |
| 3 | `CHG.VOUT+` | `SW1.+` | J2: JST-SM plug pair (red wire) | charger output 5.4 V | **new** |
| 4 | `CHG.VOUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM plug pair (black wire) | GND | **new** |
| 5 | `SW1.-` | `D1.A` | WSW: no wire: D1's anode leg soldered straight onto the lug | charger output 5.4 V | **new** |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half a jumper, soldered on (white wire) | 5 V bus | **new** |

Probe pins (spare berg pins, only to measure on): **TP25**, **TN11**

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG VOUT+ straight to the switch.
