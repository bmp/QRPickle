<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b3-rtc: DS3231 real-time clock on the I2C rows

![DS3231 real-time clock on the I2C rows](b3-rtc.svg)

Schematic, power: [b3-rtc-power.svg](b3-rtc-power.svg)

Schematic, signals: [b3-rtc-signals.svg](b3-rtc-signals.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button: station on/off |  |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger |  |
| CYD | CYD display: the ESP32 board with the screen; runs QRPickle |  |
| R2 | Resistor 1 kOhm: battery tap to the INA219: limits current if anything slips |  |
| INA | INA219 board: measures the battery voltage for the battery level |  |
| BME | BME280 sensor: indoor temperature, humidity and pressure |  |
| GPS | GPS module NEO-M8N: position and time; sends NMEA text to the CYD's IO35 |  |
| RTC | Real-time clock DS3231: keeps the time with the power off (CR2032 coin cell) | **new** |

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
| 9 | `CYD.CN1.3V3` | hole **BP52** (3.3 V rail, right half) | CN1C: the CYD's cable, its end on a berg pin | 3.3 V |  |
| 10 | `CYD.CN1.GND` | hole **BN53** (GND rail, right half) | CN1C: the CYD's cable, its end on a berg pin | GND |  |
| 11 | `CYD.CN1.IO27` | hole **A46** (column 46, row A) | CN1C: the CYD's cable, its end on a berg pin | SDA (I2C data) |  |
| 12 | `CYD.CN1.IO22` | hole **A40** (column 40, row A) | CN1C: the CYD's cable, its end on a berg pin | SCL (I2C clock) |  |
| 13 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: M-F jumper, female end on the module | 3.3 V |  |
| 14 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: M-F jumper, female end on the module | GND |  |
| 15 | `BME.SDA` | hole **E46** (column 46, row E) | BMEW: M-F jumper, female end on the module | SDA (I2C data) |  |
| 16 | `BME.SCL` | hole **E40** (column 40, row E) | BMEW: M-F jumper, female end on the module | SCL (I2C clock) |  |
| 17 | `INA.VCC` | hole **BP36** (3.3 V rail, right half) | INAW: M-F jumper, female end on the module | 3.3 V |  |
| 18 | `INA.GND` | hole **BN37** (GND rail, right half) | INAW: M-F jumper, female end on the module | GND |  |
| 19 | `INA.SDA` | hole **C46** (column 46, row C) | INAW: M-F jumper, female end on the module | SDA (I2C data) |  |
| 20 | `INA.SCL` | hole **C40** (column 40, row C) | INAW: M-F jumper, female end on the module | SCL (I2C clock) |  |
| 21 | `CHG.B+` | `R2.1` | TAP1: soldered | battery + |  |
| 22 | `R2.2` | `INA.VIN-` | TAP2: half an F-F jumper, soldered on | battery tap (through R2) |  |
| 23 | hole **TN16** (GND rail, left half) | hole **BN34** (GND rail, right half) | bench only: joins the two GND rails, so the bus has one ground even with P1 unplugged | GND |  |
| 24 | `GPS.VCC` | hole **H20** (column 20, row H) | GPSP: M-F jumper, female end on the module | 5 V bus |  |
| 25 | hole **TP20** (5 V rail, left half) | hole **J20** (column 20, row J) | bench only: the GPS's power switch: lift this jumper's female end off J20's pin to restart the GPS | 5 V bus |  |
| 26 | `GPS.GND` | hole **TN19** (GND rail, left half) | GPSP: M-F jumper, female end on the module | GND |  |
| 27 | `GPS.TX` | hole **H45** (column 45, row H) | bench only: TX into an empty strip, so it is measured alone; IO35 joins it in 2.4 | GPS data (GPS TX to IO35) |  |
| 28 | `CYD.P3.IO35` | hole **J45** (column 45, row J) | P3C: 1.25 mm cable, berg pin on the end | GPS data (GPS TX to IO35) |  |
| 29 | `RTC.VCC` | hole **BP44** (3.3 V rail, right half) | RTCW: M-F jumper, female end on the module | 3.3 V | **new** |
| 30 | `RTC.GND` | hole **BN45** (GND rail, right half) | RTCW: M-F jumper, female end on the module | GND | **new** |
| 31 | `RTC.SDA` | hole **B46** (column 46, row B) | RTCW: M-F jumper, female end on the module | SDA (I2C data) | **new** |
| 32 | `RTC.SCL` | hole **B40** (column 40, row B) | RTCW: M-F jumper, female end on the module | SCL (I2C clock) | **new** |

Not connected at this step (cover bare cable ends, don't cut them): `CYD.P1.TX`, `CYD.P1.RX`, `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.GND`, `INA.VIN+`, `GPS.RX`, `RTC.32K`, `RTC.SQW`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG OUT+ straight to the switch.
