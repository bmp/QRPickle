<!-- Generated from hardware/v0.4/station.yaml by scripts/hw/gen_hardware.py.
     Manual exception for this documentation slice: the GPS TX check below is reconciled with the
     recorded DMM reading; station.yaml remains unchanged and must be reconciled before regeneration. -->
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
- [ ] **Module CHG:** Continuity BAT- to VOUT- (the INA219's ground reference and the joined grounds assume it)
- [ ] **Module CHG:** Efficiency: battery-side and output-side current with the multimeter in series on the 10 A range, volts at each side (replaces the assumed 0.85); red lead back to V afterwards
- [ ] **Module CHG:** VOUT+ re-measured at the start of every session (the trimmer moves when bumped)
- [ ] **Module CHG:** Low load: CYD with the screen asleep for 5 minutes, the output doesn't switch off
- [ ] **Module CHG:** Charging current, station off, after 1 minute: under 1.1 A on the USB meter (1.4e; replaces the assumed in_max_a)
- [ ] **Module CHG:** Charged full (its light changes): the battery reads 4.15-4.20 V at its plug, never above 4.2 V
- [ ] **Module CHG:** Charging while running: plug a charger into CHG's USB-C with the CYD on the battery; the CYD doesn't restart (else: charge with the station off)
- [ ] **Module SW1:** With the station on for 10 minutes the switch is not warm
- [ ] **Module L1:** Voltage across L1 with the CYD at full backlight <= 0.04 V (confirms its resistance, ~0.065 Ohm)
- [ ] **Module C1:** Polarity: the stripe (-) to VOUT-
- [ ] **Module C2:** Leads cut as short as possible (long leads undo it at HF)
- [ ] **Module GPS:** A voltage regulator sits by VCC (seen in GPS-front.jpg, 2026-12-08: 5 legs; marking unreadable, owner: no better photo)
- [ ] **Module GPS:** Before connecting TX to IO35, verify the waveform at the GPS output on USB and battery with a scope or logic analyzer: logic high should be 2.8-3.6 V and must not exceed 3.6 V. The 2026-12-14 DMM reading was 1.87-3.24 V, flickering because the meter averages bursts; it does not establish the logic-high voltage. Resolve an out-of-range or uncertain level before connecting. R3 (1 kOhm) limits fault current to under 2 mA but is not a level shifter or voltage clamp.
- [ ] **Module GPS:** hwtest gps: power-up $GxTXT lines name an M8 chip (else return it as not genuine)
- [ ] **Module RTC:** Chip marked DS3231SN (a DS3231M is less accurate; anything else: return it)
- [ ] **Module RTC:** Remove the 200 Ohm charge resistor (SMD marked 201) before fitting the CR2032 (sim rtc_charge)
- [ ] **Module INA:** A0/A1 pads open (address 0x40): hwtest i2c_scan
- [ ] **Module INA:** Beep VIN+ to VIN- at the big holes: beep (the 0.1 Ohm shunt joins them)
- [ ] **Module INA:** Current reading against the multimeter: DC mV across the two big holes' joints / 0.1 Ohm, within 10 % (station on, on the battery)
- [ ] **Module INA:** The R100 shunt is not hot after 10 minutes at full backlight (confirms its assumed power rating)
- [ ] **Cable J1:** Polarity: red to BAT+ (check twice before plugging in)
- [ ] **Cable J1:** Twist the + and - leads together (about one twist per cm): less RF from the boost converter
- [ ] **Cable INAB:** Assembled with the battery unplugged; the terminal's solder joints under the INA219 covered (Kapton or tape); each screwed wire holds when tugged
- [ ] **Cable INAB:** Plug order: the adapter onto the charger's half first, the battery last; unplug the battery first
- [ ] **Cable INAB:** Twist the adapter's + and - wires together (about one twist per cm)
- [ ] **Cable INAB:** Charged full through the adapter: the battery reads at least 4.15 V at its plug (the charge end the sim ina_shunt allows)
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
