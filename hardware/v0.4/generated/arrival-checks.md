<!-- Generated from hardware/v0.4/station.yaml by scripts/hw/gen_hardware.py: do not edit. -->
# v0.4 arrival checks

Checks on the real parts that no simulation can make. Do them in build order.

- [ ] **Module CYD:** USB meter: current at full backlight with WiFi active <= 400 mA (replaces the assumed load)
- [ ] **Module CYD:** USB only: P5 VIN to P5 GND reads ~5 V (multimeter on the P5 cable's free ends); decides whether the GPS gets 5 V while the CYD is on USB
- [ ] **Module CYD:** On the battery at full backlight with WiFi: VIN at P5 >= 4.6 V and no restart in 10 minutes (no bulk capacitor fitted; if it restarts, fit C1)
- [ ] **Module BAT:** 3.6-4.2 V across the leads on arrival, pack not swollen
- [ ] **Module BAT:** Protection board visible under the tape at the wire end (else fit a 1S protection board before use)
- [ ] **Module BAT:** Swap the JST-PH plug for a JST-SM half (J1): cut and insulate one wire at a time, never both together
- [ ] **Module BAT:** CYD at full backlight with WiFi for 10 minutes on the battery: no cut-out, pack not warm (protection board's current limit unknown)
- [ ] **Module BAT:** Capacity estimate: the mAh the USB meter counts while charging a flat pack through CHG's USB-C (includes charger losses); confirmed by the runtime measured with the v0.4 battery level
- [ ] **Module BAT:** Its JST-SM half is the one whose contacts are shrouded (no exposed live metal on the pack)
- [ ] **Module CHG:** Before connecting anything: set VOUT+ to 5.4 V with the trimmer (multimeter); never connect it to the CYD without D1
- [ ] **Module CHG:** Under load (CYD running, full backlight): VOUT+ stays >= 5.2 V (replaces the assumed sag)
- [ ] **Module CHG:** Continuity BAT- to VOUT- (the INA219 tap and the joined grounds assume it)
- [ ] **Module CHG:** Efficiency: battery-side and output-side current with the multimeter in series on the 10 A range, volts at each side (replaces the assumed 0.85); red lead back to V afterwards
- [ ] **Module CHG:** VOUT+ re-measured at the start of every session (the trimmer moves when bumped)
- [ ] **Module CHG:** Low load: CYD with the screen asleep for 5 minutes, the output doesn't switch off
- [ ] **Module CHG:** Charging while running: plug a charger into CHG's USB-C with the CYD on the battery; the CYD doesn't restart (else: charge with the station off)
- [ ] **Module SW1:** With the station on for 10 minutes the switch is not warm
- [ ] **Module L1:** Voltage across L1 with the CYD at full backlight <= 0.04 V (confirms its resistance, ~0.065 Ohm)
- [ ] **Module C1:** Polarity: the stripe (-) to VOUT-
- [ ] **Module C2:** Leads cut as short as possible (long leads undo it at HF)
- [ ] **Module GPS:** A voltage regulator sits by VCC (else move VCC to BUSI 3V3 and re-run the checks)
- [ ] **Module GPS:** Read the regulator's marking: input rating >= 5.5 V
- [ ] **Module GPS:** hwtest gps: power-up $GxTXT lines name an M8 chip (else return it as not genuine)
- [ ] **Module RTC:** Chip marked DS3231SN (a DS3231M is less accurate; anything else: return it)
- [ ] **Module RTC:** Remove the 200 Ohm charge resistor (SMD marked 201) before fitting the CR2032 (sim rtc_charge)
- [ ] **Module INA:** A0/A1 pads open (address 0x40): hwtest i2c_scan
- [ ] **Cable J1:** Polarity: red to BAT+ (check twice before plugging in)
- [ ] **Cable J1:** Twist the + and - leads together (about one twist per cm): less RF from the boost converter
- [ ] **Cable J2:** Plugged only after CHG VOUT+ reads 5.4 V
- [ ] **Cable J2:** Twist the + and - leads together (about one twist per cm): less RF from the boost converter
- [ ] **Cable WD1:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
- [ ] **Cable P5C:** Twist the VIN and GND wires together
- [ ] **Cable GPSP:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
- [ ] **Cable GPSP:** Twist the 5V and GND jumpers together
- [ ] **Cable CN1C:** Wires matched to the labels printed by CN1, not by colour
- [ ] **Cable RTCW:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
- [ ] **Cable BMEW:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
- [ ] **Cable INAW:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
- [ ] **Cable TAP2:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
- [ ] **Cable TAP2:** Fit with the battery unplugged at J1 (the tap is live even with the switch off)
- [ ] **Cable INAJ:** Dupont plugs grip the pins firmly (no wobble); Kapton over them once tested
