<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b3-rtc: DS3231 real-time clock on the I2C rows

![DS3231 real-time clock on the I2C rows](b3-rtc.svg)

Schematic, power: [b3-rtc-power.svg](b3-rtc-power.svg)

Schematic, signals: [b3-rtc-signals.svg](b3-rtc-signals.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board |  |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) |  |
| SW1 | Power switch: 16 mm latching push button, lugs moulded + and − (on only when latched in): station on/off |  |
| D1 | Diode 1N5819: drops 5.4 V to about 5 V; stops USB power flowing back into the charger |  |
| CYD | CYD display: the ESP32 board with the screen; runs QRPickle |  |
| INA | INA219 board: in the battery's + lead (INAB adapter): measures the battery's voltage and current, charging and discharging |  |
| BME | BME280 sensor: indoor temperature, humidity and pressure |  |
| GPS | GPS module NEO-M8N: position and time; sends NMEA text to the CYD's IO35 |  |
| R3 | Resistor 1 kOhm: in the GPS's TX line to IO35: if the GPS's regulator ever failed, keeps 5 V from driving IO35 (under 2 mA) |  |
| RTC | Real-time clock DS3231: keeps the time with the power off (CR2032 coin cell) | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.-` | `CHG.BAT-` | J1: JST-SM plug pair (black wire) | GND |  |
| 2 | `CHG.VOUT+` | `SW1.+` | J2: JST-SM plug pair (red wire) | charger output 5.4 V |  |
| 3 | `CHG.VOUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM plug pair (black wire) | GND |  |
| 4 | `SW1.-` | `D1.A` | WSW: no wire: D1's anode leg soldered straight onto the lug | charger output 5.4 V |  |
| 5 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half a jumper, soldered on (white wire) | 5 V bus |  |
| 6 | `CYD.P5.VIN` | hole **TP29** (5 V rail, left half) | P5C: 1.25 mm cable, berg pin on the end (yellow wire) | 5 V bus |  |
| 7 | `CYD.P5.GND` | hole **TN28** (GND rail, left half) | P5C: 1.25 mm cable, berg pin on the end (black wire) | GND |  |
| 8 | `CYD.CN1.3V3` | hole **BP52** (3.3 V rail, right half) | CN1C: the CYD's cable, its end on a berg pin (red wire) | 3.3 V |  |
| 9 | `CYD.CN1.GND` | hole **BN53** (GND rail, right half) | CN1C: the CYD's cable, its end on a berg pin (black wire) | GND |  |
| 10 | `CYD.CN1.IO27` | hole **J46** (column 46, row J) | CN1C: the CYD's cable, its end on a berg pin (yellow wire) | SDA (I2C data) |  |
| 11 | `CYD.CN1.IO22` | hole **J40** (column 40, row J) | CN1C: the CYD's cable, its end on a berg pin (blue wire) | SCL (I2C clock) |  |
| 12 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: M-F jumper, female end on the module | 3.3 V |  |
| 13 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: M-F jumper, female end on the module | GND |  |
| 14 | `BME.SDA` | hole **F46** (column 46, row F) | BMEW: M-F jumper, female end on the module | SDA (I2C data) |  |
| 15 | `BME.SCL` | hole **F40** (column 40, row F) | BMEW: M-F jumper, female end on the module | SCL (I2C clock) |  |
| 16 | `INA.VCC` | hole **BP35** (3.3 V rail, right half) | INAW: M-F jumper, female end on the module | 3.3 V |  |
| 17 | `INA.GND` | hole **BN37** (GND rail, right half) | INAW: M-F jumper, female end on the module | GND |  |
| 18 | `INA.SDA` | hole **H46** (column 46, row H) | INAW: M-F jumper, female end on the module | SDA (I2C data) |  |
| 19 | `INA.SCL` | hole **H40** (column 40, row H) | INAW: M-F jumper, female end on the module | SCL (I2C clock) |  |
| 20 | `BAT.+` | `INA.VIN+` | J1: JST-SM plug pair (red wire) | battery + |  |
| 21 | `INA.VIN-` | `CHG.BAT+` | INAB: JST-SM plug pair | battery + |  |
| 22 | hole **TN16** (GND rail, left half) | hole **BN32** (GND rail, right half) | bench only: joins the two GND rails, so the bus has one ground even with P5 unplugged | GND |  |
| 23 | `GPS.VCC` | hole **TP20** (5 V rail, left half) | GPSP: M-F jumper, female end on the module | 5 V bus |  |
| 24 | `GPS.GND` | hole **TN19** (GND rail, left half) | GPSP: M-F jumper, female end on the module | GND |  |
| 25 | `GPS.TX` | hole **C45** (column 45, row C) | bench only: TX into an empty strip, so it is measured alone; R3 links it to the IO35 strip in 2.4 | GPS data (GPS TX to R3) |  |
| 26 | `R3.1` | hole **D45** (column 45, row D) | P3C: R3's leg, straight into the board (the GPS TX strip) | GPS data (GPS TX to R3) |  |
| 27 | `R3.2` | hole **D49** (column 49, row D) | P3C: R3's leg, straight into the board (the IO35 strip) | GPS data (R3 to IO35) |  |
| 28 | `CYD.P3.IO35` | hole **A49** (column 49, row A) | P3C: 1.25 mm cable, berg pin on the end | GPS data (R3 to IO35) |  |
| 29 | `RTC.VCC` | hole **BP44** (3.3 V rail, right half) | RTCW: M-F jumper, female end on the module | 3.3 V | **new** |
| 30 | `RTC.GND` | hole **BN45** (GND rail, right half) | RTCW: M-F jumper, female end on the module | GND | **new** |
| 31 | `RTC.SDA` | hole **I46** (column 46, row I) | RTCW: M-F jumper, female end on the module | SDA (I2C data) | **new** |
| 32 | `RTC.SCL` | hole **I40** (column 40, row I) | RTCW: M-F jumper, female end on the module | SCL (I2C clock) | **new** |

Taped off, off the board: `CYD.P5.TX` (blue wire), `CYD.P5.RX` (red wire)

Probe pins (spare berg pins, only to measure on): **TP25**, **TN11**, **G40**, **G46**, **BP55**, **BN47**, **E45**, **E49**

Not used at this step (nothing goes on these pins yet): `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.GND`, `GPS.RX`, `RTC.32K`, `RTC.SQW`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG VOUT+ straight to the switch.
