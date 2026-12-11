<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-4-ina: INA219 battery level on the I2C rows

![INA219 battery level on the I2C rows](b1-4-ina.svg)

Schematic, power: [b1-4-ina-power.svg](b1-4-ina-power.svg)

Schematic, signals: [b1-4-ina-signals.svg](b1-4-ina-signals.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button, lugs moulded + and − (on only when latched in): station on/off |  |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger |  |
| CYD | CYD display: the ESP32 board with the screen; runs QRPickle |  |
| R2 | Resistor 1 kOhm: battery tap to the INA219: limits current if anything slips | **new** |
| INA | INA219 board: measures the battery voltage for the battery level | **new** |
| BME | BME280 sensor: indoor temperature, humidity and pressure | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.BAT+` | J1: JST-SM plug pair (red wire) | battery + |  |
| 2 | `BAT.-` | `CHG.BAT-` | J1: JST-SM plug pair (black wire) | GND |  |
| 3 | `CHG.VOUT+` | `SW1.+` | J2: JST-SM plug pair (red wire) | charger output 5.4 V |  |
| 4 | `CHG.VOUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM plug pair (black wire) | GND |  |
| 5 | `SW1.-` | `D1.A` | WSW: no wire: D1's anode leg soldered straight onto the lug | charger output 5.4 V |  |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half a jumper, soldered on (white wire) | 5 V bus |  |
| 7 | `CYD.P5.VIN` | hole **TP29** (5 V rail, left half) | P5C: 1.25 mm cable, berg pin on the end (yellow wire) | 5 V bus |  |
| 8 | `CYD.P5.GND` | hole **TN28** (GND rail, left half) | P5C: 1.25 mm cable, berg pin on the end (black wire) | GND |  |
| 9 | `CYD.CN1.3V3` | hole **BP52** (3.3 V rail, right half) | CN1C: the CYD's cable, its end on a berg pin (red wire) | 3.3 V | **new** |
| 10 | `CYD.CN1.GND` | hole **BN53** (GND rail, right half) | CN1C: the CYD's cable, its end on a berg pin (black wire) | GND | **new** |
| 11 | `CYD.CN1.IO27` | hole **J46** (column 46, row J) | CN1C: the CYD's cable, its end on a berg pin (yellow wire) | SDA (I2C data) | **new** |
| 12 | `CYD.CN1.IO22` | hole **J40** (column 40, row J) | CN1C: the CYD's cable, its end on a berg pin (blue wire) | SCL (I2C clock) | **new** |
| 13 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: M-F jumper, female end on the module | 3.3 V | **new** |
| 14 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: M-F jumper, female end on the module | GND | **new** |
| 15 | `BME.SDA` | hole **F46** (column 46, row F) | BMEW: M-F jumper, female end on the module | SDA (I2C data) | **new** |
| 16 | `BME.SCL` | hole **F40** (column 40, row F) | BMEW: M-F jumper, female end on the module | SCL (I2C clock) | **new** |
| 17 | `INA.VCC` | hole **BP35** (3.3 V rail, right half) | INAW: M-F jumper, female end on the module | 3.3 V | **new** |
| 18 | `INA.GND` | hole **BN37** (GND rail, right half) | INAW: M-F jumper, female end on the module | GND | **new** |
| 19 | `INA.SDA` | hole **H46** (column 46, row H) | INAW: M-F jumper, female end on the module | SDA (I2C data) | **new** |
| 20 | `INA.SCL` | hole **H40** (column 40, row H) | INAW: M-F jumper, female end on the module | SCL (I2C clock) | **new** |
| 21 | `CHG.BAT+` | `R2.1` | TAP1: soldered | battery + | **new** |
| 22 | `R2.2` | `INA.VIN-` | TAP2: half a jumper, soldered on | battery tap (through R2) | **new** |
| 23 | hole **TN16** (GND rail, left half) | hole **BN32** (GND rail, right half) | bench only: joins the two GND rails, so the bus has one ground even with P5 unplugged | GND | **new** |

Taped off, off the board: `CYD.P5.TX` (blue wire), `CYD.P5.RX` (red wire)

Probe pins (spare berg pins, only to measure on): **TP25**, **TN11**, **G40**, **G46**, **BP55**, **BN47**

Not used at this step (nothing goes on these pins yet): `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.IO35`, `CYD.P3.GND`, `INA.VIN+`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG VOUT+ straight to the switch.
