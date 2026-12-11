<!-- Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit. -->
# b1-1-charger: Battery and charger, on their own

![Battery and charger, on their own](b1-1-charger.svg)

Schematic, power: [b1-1-charger-power.svg](b1-1-charger-power.svg)

| Part | What it is | |
|---|---|---|
| BAT | LiPo battery: 3.7 V 2500 mAh pack with protection board | **new** |
| CHG | Charger / boost module: charges the battery from USB-C and boosts it to 5.4 V (not the INA219) | **new** |

| # | From | To | What it is | Net | |
|---|---|---|---|---|---|
| 1 | `BAT.+` | `CHG.BAT+` | J1: JST-SM plug pair (red wire) | battery + | **new** |
| 2 | `BAT.-` | `CHG.BAT-` | J1: JST-SM plug pair (black wire) | GND | **new** |

Not used at this step (nothing goes on these pins yet): `CHG.VOUT+`, `CHG.VOUT-`
