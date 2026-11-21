<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-4-ina: INA219 battery level on the I2C rows

![INA219 battery level on the I2C rows](b1-4-ina.svg)

Schematic, power: [b1-4-ina-power.svg](b1-4-ina-power.svg)

Schematic, signals: [b1-4-ina-signals.svg](b1-4-ina-signals.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button: station on/off |  |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger |  |
| CYD | CYD display: the ESP32 board with the screen; runs QRPickle |  |
| R2 | Resistor 1 kOhm: battery tap to the INA219: limits current if anything slips | **new** |
| INA | INA219 board: measures the battery voltage for the battery level | **new** |
| BME | BME280 sensor: indoor temperature, humidity and pressure | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.B+` | J1: JST-SM plug pair | battery + |  |
| 2 | `BAT.-` | `CHG.B-` | J1: JST-SM plug pair | GND |  |
| 3 | `CHG.OUT+` | `SW1.COM` | J2: JST-SM plug pair | charger output 5.4 V |  |
| 4 | `CHG.OUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM plug pair | GND |  |
| 5 | `SW1.NO` | `D1.A` | WSW: soldered | charger output 5.4 V |  |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half an F-F jumper, soldered on | 5 V bus |  |
| 7 | `CYD.P1.VIN` | hole **TP29** (5 V rail, left half) | P1C: 1.25 mm cable, berg pin on the end | 5 V bus |  |
| 8 | `CYD.P1.GND` | hole **TN30** (GND rail, left half) | P1C: 1.25 mm cable, berg pin on the end | GND |  |
| 9 | `CYD.CN1.3V3` | hole **BP52** (3.3 V rail, right half) | CN1C: the CYD's cable, its end on a berg pin | 3.3 V | **new** |
| 10 | `CYD.CN1.GND` | hole **BN53** (GND rail, right half) | CN1C: the CYD's cable, its end on a berg pin | GND | **new** |
| 11 | `CYD.CN1.IO27` | hole **A46** (column 46, row A) | CN1C: the CYD's cable, its end on a berg pin | SDA (I2C data) | **new** |
| 12 | `CYD.CN1.IO22` | hole **A40** (column 40, row A) | CN1C: the CYD's cable, its end on a berg pin | SCL (I2C clock) | **new** |
| 13 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: M-F jumper, female end on the module | 3.3 V | **new** |
| 14 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: M-F jumper, female end on the module | GND | **new** |
| 15 | `BME.SDA` | hole **E46** (column 46, row E) | BMEW: M-F jumper, female end on the module | SDA (I2C data) | **new** |
| 16 | `BME.SCL` | hole **E40** (column 40, row E) | BMEW: M-F jumper, female end on the module | SCL (I2C clock) | **new** |
| 17 | `INA.VCC` | hole **BP36** (3.3 V rail, right half) | INAW: M-F jumper, female end on the module | 3.3 V | **new** |
| 18 | `INA.GND` | hole **BN37** (GND rail, right half) | INAW: M-F jumper, female end on the module | GND | **new** |
| 19 | `INA.SDA` | hole **C46** (column 46, row C) | INAW: M-F jumper, female end on the module | SDA (I2C data) | **new** |
| 20 | `INA.SCL` | hole **C40** (column 40, row C) | INAW: M-F jumper, female end on the module | SCL (I2C clock) | **new** |
| 21 | `CHG.B+` | `R2.1` | TAP1: soldered | battery + | **new** |
| 22 | `R2.2` | `INA.VIN-` | TAP2: half an F-F jumper, soldered on | battery tap (through R2) | **new** |
| 23 | `INA.VIN+` | `INA.VIN-` | INAJ: F-F jumper | battery tap (through R2) | **new** |
| 24 | hole **TN16** (GND rail, left half) | hole **BN34** (GND rail, right half) | bench only: joins the two GND rails, so the bus has one ground even with P1 unplugged | GND | **new** |

Not connected at this step (cover bare cable ends, don't cut them): `CYD.P1.TX`, `CYD.P1.RX`, `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.IO35`, `CYD.P3.GND`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG OUT+ straight to the switch.
