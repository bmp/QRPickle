<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b2-2-gps-tx: GPS TX to the CYD's IO35

![GPS TX to the CYD's IO35](b2-2-gps-tx.svg)

| # | From | To | Stands for | Net |
|---|---|---|---|---|
| 1 | `CYD.P1.VIN` | hole **TP29** (5 V rail, left half) | P1C: 1.25 mm 4-pin cable to CYD P1 (TX and RX wires left unconnected, ends covered) | 5 V bus |
| 2 | `CYD.P1.GND` | hole **TN30** (GND rail, left half) | P1C: 1.25 mm 4-pin cable to CYD P1 (TX and RX wires left unconnected, ends covered) | GND |
| 3 | `GPS.VCC` | hole **TP20** (5 V rail, left half) | GPSP: 2 F-F jumpers, bus to GPS power | 5 V bus |
| 4 | `GPS.GND` | hole **TN19** (GND rail, left half) | GPSP: 2 F-F jumpers, bus to GPS power | GND |
| 5 | `GPS.TX` | `CYD.P3.IO35` | P3C: 1.25 mm 4-pin cable to CYD P3 (only IO35 used; IO21, IO22, GND ends covered) | GPS data (GPS TX to IO35) |

Not connected in this step (cover bare ends, don't cut them): `CYD.P1.TX`, `CYD.P1.RX`, `CYD.P3.IO22`, `CYD.P3.IO21`, `CYD.P3.GND`, `GPS.RX`
