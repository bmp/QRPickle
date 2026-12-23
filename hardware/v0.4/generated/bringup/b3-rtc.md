<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b3-rtc: DS3231 real-time clock, upright in row F, columns 48-53, on the bus at columns 50-51

![DS3231 real-time clock, upright in row F, columns 48-53, on the bus at columns 50-51](b3-rtc.svg)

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
| 8 | `INA.VCC` | hole **F38** (column 38, row F) | INAW: M-F jumper, female end on the module | 3.3 V |  |
| 9 | `INA.GND` | hole **F39** (column 39, row F) | INAW: M-F jumper, female end on the module | GND |  |
| 10 | `INA.SCL` | hole **F40** (column 40, row F) | INAW: M-F jumper, female end on the module | SCL (I2C clock) |  |
| 11 | `INA.SDA` | hole **F41** (column 41, row F) | INAW: M-F jumper, female end on the module | SDA (I2C data) |  |
| 12 | hole **J38** (column 38, row J) | hole **BP38** (3.3 V rail, right half) | bench only: U-wire: the INA219's VCC strip to the 3.3 V rail | 3.3 V |  |
| 13 | hole **J39** (column 39, row J) | hole **BN39** (GND rail, right half) | bench only: U-wire: the INA219's GND strip to the GND rail | GND |  |
| 14 | hole **J40** (column 40, row J) | hole **J50** (column 50, row J) | bench only: U-wire: SCL from column 40 to column 50 | SCL (I2C clock) |  |
| 15 | hole **I41** (column 41, row I) | hole **I51** (column 51, row I) | bench only: U-wire: SDA from column 41 to column 51 | SDA (I2C data) |  |
| 16 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: M-F jumper, female end on the module | 3.3 V |  |
| 17 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: M-F jumper, female end on the module | GND |  |
| 18 | `BME.SCL` | hole **H40** (column 40, row H) | BMEW: M-F jumper, female end on the module | SCL (I2C clock) |  |
| 19 | `BME.SDA` | hole **H41** (column 41, row H) | BMEW: M-F jumper, female end on the module | SDA (I2C data) |  |
| 20 | `CYD.CN1.3V3` | hole **BP46** (3.3 V rail, right half) | CN1C: the CYD's cable, its end on a berg pin (red wire) | 3.3 V |  |
| 21 | `CYD.CN1.GND` | hole **BN46** (GND rail, right half) | CN1C: the CYD's cable, its end on a berg pin (black wire) | GND |  |
| 22 | `CYD.CN1.IO22` | hole **H50** (column 50, row H) | CN1C: the CYD's cable, its end on a berg pin (blue wire) | SCL (I2C clock) |  |
| 23 | `CYD.CN1.IO27` | hole **H51** (column 51, row H) | CN1C: the CYD's cable, its end on a berg pin (yellow wire) | SDA (I2C data) |  |
| 24 | `BAT.+` | `INA.VIN+` | J1: JST-SM plug pair (red wire) | battery + |  |
| 25 | `INA.VIN-` | `CHG.BAT+` | INAB: JST-SM plug pair | battery + |  |
| 26 | hole **TN16** (GND rail, left half) | hole **BN32** (GND rail, right half) | bench only: joins the two GND rails, so the bus has one ground even with P5 unplugged | GND |  |
| 27 | `GPS.VCC` | hole **TP20** (5 V rail, left half) | GPSP: M-F jumper, female end on the module | 5 V bus |  |
| 28 | `GPS.GND` | hole **TN19** (GND rail, left half) | GPSP: M-F jumper, female end on the module | GND |  |
| 29 | `GPS.TX` | hole **C47** (column 47, row C) | bench only: TX into an empty strip, so it is measured alone; R3 links it to the IO35 strip in 2.4 | GPS data (GPS TX to R3) |  |
| 30 | `R3.1` | hole **D47** (column 47, row D) | GPST: R3's leg, straight into the board (the GPS TX strip) | GPS data (GPS TX to R3) |  |
| 31 | `R3.2` | hole **D51** (column 51, row D) | P3C: R3's leg, straight into the board (the IO35 strip) | GPS data (R3 to IO35) |  |
| 32 | `CYD.P3.IO35` | hole **A51** (column 51, row A) | P3C: 1.25 mm cable, berg pin on the end | GPS data (R3 to IO35) |  |
| 33 | `RTC.SCL` | hole **F50** (column 50, row F) | RTCW: the clock's header pin, straight into the board | SCL (I2C clock) | **new** |
| 34 | `RTC.SDA` | hole **F51** (column 51, row F) | RTCW: the clock's header pin, straight into the board | SDA (I2C data) | **new** |
| 35 | `RTC.VCC` | hole **F52** (column 52, row F) | RTCW: the clock's header pin, straight into the board | 3.3 V | **new** |
| 36 | `RTC.GND` | hole **F53** (column 53, row F) | RTCW: the clock's header pin, straight into the board | GND | **new** |
| 37 | hole **J52** (column 52, row J) | hole **BP52** (3.3 V rail, right half) | bench only: U-wire: the clock's VCC strip to the 3.3 V rail | 3.3 V | **new** |
| 38 | hole **J53** (column 53, row J) | hole **BN53** (GND rail, right half) | bench only: U-wire: the clock's GND strip to the GND rail | GND | **new** |

Taped off, off the board: `CYD.P5.TX` (blue wire), `CYD.P5.RX` (red wire)

Probe pins (spare berg pins, only to measure on): **TP25**, **TN11**, **I40**, **G50**, **G51**, **BP55**, **BN47**, **B47**, **B51**

Not used at this step (nothing goes on these pins yet): `CYD.P3.IO21`, `CYD.P3.IO22`, `CYD.P3.GND`, `GPS.RX`, `RTC.32K`, `RTC.SQW`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG VOUT+ straight to the switch.
