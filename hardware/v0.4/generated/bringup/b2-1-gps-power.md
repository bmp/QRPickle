<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b2-1-gps-power: GPS on the 5 V rail, its TX still free

![GPS on the 5 V rail, its TX still free](b2-1-gps-power.svg)

| # | From | To | Stands for | Net |
|---|---|---|---|---|
| 1 | `CYD.P1.VIN` | hole **TP29** (5 V rail, left half) | P1C: 1.25 mm 4-pin cable to CYD P1 (TX and RX wires left unconnected, ends covered) | 5 V bus |
| 2 | `CYD.P1.GND` | hole **TN30** (GND rail, left half) | P1C: 1.25 mm 4-pin cable to CYD P1 (TX and RX wires left unconnected, ends covered) | GND |
| 3 | `GPS.VCC` | hole **TP20** (5 V rail, left half) | GPSP: 2 F-F jumpers, bus to GPS power | 5 V bus |
| 4 | `GPS.GND` | hole **TN19** (GND rail, left half) | GPSP: 2 F-F jumpers, bus to GPS power | GND |

Not connected in this step (cover bare ends, don't cut them): `CYD.P1.TX`, `CYD.P1.RX`, `CYD.P3.IO35`, `CYD.P3.IO22`, `CYD.P3.IO21`, `CYD.P3.GND`, `GPS.RX`, `GPS.TX`
