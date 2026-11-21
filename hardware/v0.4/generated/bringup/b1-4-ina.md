<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-4-ina: INA219 battery level on the I2C rows

![INA219 battery level on the I2C rows](b1-4-ina.svg)

| # | From | To | Stands for | Net |
|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.B+` | J1: JST-SM 2-pin plug pair | battery + |
| 2 | `BAT.-` | `CHG.B-` | J1: JST-SM 2-pin plug pair | GND |
| 3 | `CHG.OUT+` | `SW1.COM` | J2: JST-SM 2-pin plug pair | charger output 5.4 V |
| 4 | `CHG.OUT-` | hole **TN22** (GND rail, left half) | J2: JST-SM 2-pin plug pair | GND |
| 5 | `SW1.NO` | `D1.A` | WSW: soldered lead inside the switch assembly | charger output 5.4 V |
| 6 | `D1.K` | hole **TP26** (5 V rail, left half) | WD1: half of a F-F jumper soldered to D1's cathode | 5 V bus |
| 7 | `CYD.P1.VIN` | hole **TP29** (5 V rail, left half) | P1C: 1.25 mm 4-pin cable to CYD P1 (TX and RX wires left unconnected, ends covered) | 5 V bus |
| 8 | `CYD.P1.GND` | hole **TN30** (GND rail, left half) | P1C: 1.25 mm 4-pin cable to CYD P1 (TX and RX wires left unconnected, ends covered) | GND |
| 9 | `CYD.CN1.3V3` | hole **BP52** (3.3 V rail, right half) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | 3.3 V |
| 10 | `CYD.CN1.GND` | hole **BN53** (GND rail, right half) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | GND |
| 11 | `CYD.CN1.IO27` | hole **A46** (column 46, row A) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | SDA |
| 12 | `CYD.CN1.IO22` | hole **A40** (column 40, row A) | CN1C: the CYD's own 1.25 mm cable, CN1 to the I2C bus board | SCL |
| 13 | `BME.VIN` | hole **BP57** (3.3 V rail, right half) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | 3.3 V |
| 14 | `BME.GND` | hole **BN58** (GND rail, right half) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | GND |
| 15 | `BME.SDA` | hole **E46** (column 46, row E) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | SDA |
| 16 | `BME.SCL` | hole **E40** (column 40, row E) | BMEW: 4 F-F jumpers, I2C bus to the BME280 | SCL |
| 17 | `INA.VCC` | hole **BP36** (3.3 V rail, right half) | INAW: 4 F-F jumpers, I2C bus to the INA219 | 3.3 V |
| 18 | `INA.GND` | hole **BN37** (GND rail, right half) | INAW: 4 F-F jumpers, I2C bus to the INA219 | GND |
| 19 | `INA.SDA` | hole **C46** (column 46, row C) | INAW: 4 F-F jumpers, I2C bus to the INA219 | SDA |
| 20 | `INA.SCL` | hole **C40** (column 40, row C) | INAW: 4 F-F jumpers, I2C bus to the INA219 | SCL |
| 21 | `CHG.B+` | `R2.1` | TAP1: R2 soldered to CHG's B+ pad, heat-shrunk | battery + |
| 22 | `R2.2` | `INA.VIN-` | TAP2: half of a F-F jumper from R2 to the INA219's VIN- | battery tap |
| 23 | `INA.VIN+` | `INA.VIN-` | INAJ: 1 F-F jumper joining the INA219's VIN+ and VIN- (voltage only) | battery tap |
| 24 | hole **TN16** (GND rail, left half) | hole **BN34** (GND rail, right half) | bench only: joins the two GND rails, so the bus has one ground even with P1 unplugged | GND |

Not connected in this step (cover bare ends, don't cut them): `CYD.P1.TX`, `CYD.P1.RX`

Bench variant `no_filter`: L1, C1 and C2 are planned, not ordered: J2 goes from CHG OUT+ straight to the switch.
