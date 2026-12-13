<!-- Generated from hardware/v0.4/station.yaml by scripts/hw/gen_hardware.py: do not edit. -->
# v0.4 connections

| Cable | What | From | To | Net |
|---|---|---|---|---|
| J1 | JST-SM 2-pin plug pair | BAT.+ | INA.VIN+ | VBAT |
| J1 | JST-SM 2-pin plug pair | BAT.- | CHG.BAT- | GND |
| INAB | INA219 adapter: a JST-SM pair cut in two, plugged between J1's halves; its pin half mates the battery's half, its socket half the charger's. + wires screwed into the INA219's terminal (VIN+ and VIN- sides), the two - wires soldered together (heat-shrink) | INA.VIN- | CHG.BAT+ | VBAT |
| J2 | JST-SM 2-pin plug pair | L1.2 | SW1.+ | VFILT |
| J2 | JST-SM 2-pin plug pair | CHG.VOUT- | BUSP.GND.1 | GND |
| WL1 | L1 soldered to CHG's VOUT+ pad, inside the shielded compartment | CHG.VOUT+ | L1.1 | VBOOST |
| WC1 | C1 soldered between L1's output and CHG's VOUT- pad | L1.2 | C1.+ | VFILT |
| WC1 | C1 soldered between L1's output and CHG's VOUT- pad | C1.- | CHG.VOUT- | GND |
| WC2 | C2 soldered beside C1, leads as short as possible | L1.2 | C2.1 | VFILT |
| WC2 | C2 soldered beside C1, leads as short as possible | C2.2 | CHG.VOUT- | GND |
| WSW | soldered lead inside the switch assembly | SW1.- | D1.A | VFILT |
| WD1 | half of a jumper soldered to D1's cathode (owner's: a pin end, straight into the board) | D1.K | BUSP.5V.1 | BUS5V |
| P5C | 1.25 mm 4-pin cable to CYD P5 (TX and RX wires left unconnected, ends covered) | BUSP.5V.2 | CYD.P5.VIN | BUS5V |
| P5C | 1.25 mm 4-pin cable to CYD P5 (TX and RX wires left unconnected, ends covered) | BUSP.GND.2 | CYD.P5.GND | GND |
| GPSP | 2 F-F jumpers, bus to GPS power | BUSP.5V.3 | GPS.VCC | BUS5V |
| GPSP | 2 F-F jumpers, bus to GPS power | BUSP.GND.3 | GPS.GND | GND |
| P3C | 1.25 mm 4-pin cable to CYD P3 (only IO35 used; IO21, IO22, GND ends covered), R3 in line in its IO35 wire (on the bench: R3's legs in the breadboard between the GPS TX strip and the IO35 strip) | GPS.TX | R3.1 | GPS.TX |
| P3C | 1.25 mm 4-pin cable to CYD P3 (only IO35 used; IO21, IO22, GND ends covered), R3 in line in its IO35 wire (on the bench: R3's legs in the breadboard between the GPS TX strip and the IO35 strip) | R3.2 | CYD.P3.IO35 | CYD.P3.IO35 |
| CN1C | the CYD's own 1.25 mm cable, CN1 to the I2C bus board | CYD.CN1.3V3 | BUSI.3V3.1 | V3V3 |
| CN1C | the CYD's own 1.25 mm cable, CN1 to the I2C bus board | CYD.CN1.IO27 | BUSI.SDA.1 | BME.SDA |
| CN1C | the CYD's own 1.25 mm cable, CN1 to the I2C bus board | CYD.CN1.IO22 | BUSI.SCL.1 | BME.SCL |
| CN1C | the CYD's own 1.25 mm cable, CN1 to the I2C bus board | CYD.CN1.GND | BUSI.GND.1 | GND |
| RTCW | 4 F-F jumpers, I2C bus to the RTC's 6-pin side | BUSI.3V3.2 | RTC.VCC | V3V3 |
| RTCW | 4 F-F jumpers, I2C bus to the RTC's 6-pin side | BUSI.SDA.2 | RTC.SDA | BME.SDA |
| RTCW | 4 F-F jumpers, I2C bus to the RTC's 6-pin side | BUSI.SCL.2 | RTC.SCL | BME.SCL |
| RTCW | 4 F-F jumpers, I2C bus to the RTC's 6-pin side | BUSI.GND.2 | RTC.GND | GND |
| BMEW | 4 F-F jumpers, I2C bus to the BME280 | BUSI.3V3.3 | BME.VIN | V3V3 |
| BMEW | 4 F-F jumpers, I2C bus to the BME280 | BUSI.SDA.3 | BME.SDA | BME.SDA |
| BMEW | 4 F-F jumpers, I2C bus to the BME280 | BUSI.SCL.3 | BME.SCL | BME.SCL |
| BMEW | 4 F-F jumpers, I2C bus to the BME280 | BUSI.GND.3 | BME.GND | GND |
| INAW | 4 F-F jumpers, I2C bus to the INA219 | BUSI.3V3.4 | INA.VCC | V3V3 |
| INAW | 4 F-F jumpers, I2C bus to the INA219 | BUSI.SDA.4 | INA.SDA | BME.SDA |
| INAW | 4 F-F jumpers, I2C bus to the INA219 | BUSI.SCL.4 | INA.SCL | BME.SCL |
| INAW | 4 F-F jumpers, I2C bus to the INA219 | BUSI.GND.4 | INA.GND | GND |

Not connected (ends covered, not cut):

- CYD.P3.IO21
- CYD.P3.IO22
- CYD.P5.RX
- CYD.P5.TX
- GPS.RX
- RTC.32K
- RTC.SQW
