<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b3-rtc: DS3231 real-time clock on the I2C rows

![DS3231 real-time clock on the I2C rows](b3-rtc.svg)

| # | From | To | Stands for | Net |
|---|---|---|---|---|
| 1 | `CYD.CN1.3V3` | hole **BP52** (3.3 V rail, right half) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | 3.3 V |
| 2 | `CYD.CN1.GND` | hole **BN53** (GND rail, right half) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | GND |
| 3 | `CYD.CN1.IO27` | hole **A46** (column 46, row A) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | SDA |
| 4 | `CYD.CN1.IO22` | hole **A40** (column 40, row A) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | SCL |
| 5 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | 3.3 V |
| 6 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | GND |
| 7 | `BME.SDA` | hole **E46** (column 46, row E) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | SDA |
| 8 | `BME.SCL` | hole **E40** (column 40, row E) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | SCL |
| 9 | `RTC.VCC` | hole **BP44** (3.3 V rail, right half) | RTCW: 4 F-F jumpers, I2C bus to the RTC's 6-pin side | 3.3 V |
| 10 | `RTC.GND` | hole **BN45** (GND rail, right half) | RTCW: 4 F-F jumpers, I2C bus to the RTC's 6-pin side | GND |
| 11 | `RTC.SDA` | hole **B46** (column 46, row B) | RTCW: 4 F-F jumpers, I2C bus to the RTC's 6-pin side | SDA |
| 12 | `RTC.SCL` | hole **B40** (column 40, row B) | RTCW: 4 F-F jumpers, I2C bus to the RTC's 6-pin side | SCL |

Not connected in this step (cover bare ends, don't cut them): `RTC.32K`, `RTC.SQW`
