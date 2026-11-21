# 1. Power: battery, charger, switch, diode and battery level

The battery feeds the **charger** (CHG in the pictures): a small charge-and-boost board that charges the
battery from its USB-C port and turns 3.7 V into 5.4 V. It is a separate board from the INA219. A latching
push switch turns the station on. A diode (D1) drops the voltage to about 5 V and stops the CYD's USB
power flowing back into the charger. The INA219 then reads the battery's voltage for the battery level.

Each part is checked on its own before it feeds the CYD. Keep the CYD's USB cable **unplugged**
while the station switch is on (the one exception is step 1.4f).

You need: the battery (BAT), the charger (CHG), the JST-SM plug pairs (J1, J2), the switch (SW1), a
1N5819 diode (D1), a 1 kΩ resistor (R2: brown, black, red), the INA219 board, header pins, F-F and
M-F jumpers, berg pins, heat-shrink, the P1 cable from page 0, the multimeter, the USB meter, a USB
phone charger.

**The charger isn't filtered yet.** The final design puts a coil and two capacitors after the
charger to keep its switching noise off HF. They aren't fitted for these tests (`no_filter` in the
wiring tables), which changes nothing electrically.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `BAT-front.jpg`, `BAT-back.jpg` | The battery (BAT), both sides, the protection board end visible | 1.1, before cutting the plug |
| `CHG-front.jpg`, `CHG-back.jpg` | The charger (CHG), both sides: pad labels, trimmer, USB-C, any button | 1.2, before soldering |
| `SW1-lugs.jpg` | The switch (SW1) from the side, its lugs visible | 1.3, before soldering |
| `D1-R2.jpg` | The diode (D1) and the 1 kΩ resistor (R2) side by side | 1.3 |
| `switch-assembly.jpg` | The switch with D1, J2 and the jumper half soldered on | After 1.3 |
| `b1-2-switch.jpg` | The bench after 1.3 | After 1.3 |
| `b1-3-cyd.jpg` | The bench with the CYD running on the battery | After 1.4 |
| `INA-front.jpg`, `INA-back.jpg` | The INA219 board (INA), both sides, pins soldered | 1.5 a |
| `BME-front.jpg`, `BME-back.jpg` | The BME280 sensor (BME), both sides | 1.5 b |
| `b1-4-ina.jpg` | The bench after 1.5 | After 1.5 |

## 1.1 The battery

1. Look: the pack is flat (not swollen), and there's a small circuit board under the tape where the
   wires leave the pack. That's the protection board. **No protection board: stop.** The pack needs
   one before use.
2. DC volts across the plug's two contacts (red probe on the red wire): **3.6 to 4.2 V**.
3. Fit the JST-SM plug, **one wire at a time** (cutting both at once can short the pack):
   1. Take a JST-SM pair. On the battery goes the half whose metal contacts are **hidden inside the
      housing**, so nothing live can be touched.
   2. Cut the red wire only, just behind the old plug. Strip 5 mm, slide on heat-shrink, solder it to
      the plug half's red wire, shrink it.
   3. Then the black wire the same way.
4. DC volts at the new plug: 3.6 to 4.2 V, red positive.


## 1.2 The charger, on its own

![Battery and charger, on their own](../generated/bringup/b1-1-charger.svg)

Schematic, power:

![Battery and charger, on their own: power schematic](../generated/bringup/b1-1-charger-power.svg)

Wiring table, every wire: [b1-1-charger](../generated/bringup/b1-1-charger.md)

1. Solder the other half of J1 to the charger's battery pads (marked B+ and B−, or BAT+ and BAT−):
   red to B+, black to B−.
2. Battery unplugged: beep test B− to OUT−: **beep** (the design relies on it).
3. Nothing connected to the output. Plug in J1. DC volts from **OUT+** (red probe) to **OUT−**.
4. Turn the trimmer (the small adjusting screw on the charger) slowly until it reads **5.40 V** (5.37 to 5.43
   is fine). It may take many turns. **Above 5.5 V, don't connect anything.**
5. Wait 2 minutes and read it again. If it fell to the battery's voltage (about 4 V) or to 0 V, the
   charger switches itself off when nothing draws current. Note how long it took. That's fine for
   now; step 1.4d tests it with the CYD.
6. If it reads 0 V from the start: the charger may need a press on its button (if it has one). If
   that doesn't help, stop and ask.

Re-measure OUT+ at the start of **every** session: the trimmer moves when it's bumped.


## 1.3 Switch and diode to the 5 V rail

![Switch and diode to the 5 V rail](../generated/bringup/b1-2-switch.svg)

Schematic, power:

![Switch and diode to the 5 V rail: power schematic](../generated/bringup/b1-2-switch-power.svg)

Wiring table, every wire: [b1-2-switch](../generated/bringup/b1-2-switch.md)

![The switch assembly: SW1 with D1 soldered to its NO lug](../generated/bringup/switch-assembly.svg)

1. **Find the switch's lugs with the beep test.** Button out (off): the pair that beeps is COM and
   NC. Button pressed in (latched): the pair that beeps now is COM and NO. COM is the lug in both
   pairs. NC stays unused.
2. **J2 on the charger:** the half with hidden contacts on the charger's OUT pads: red to OUT+, black to OUT−.
3. **J2's other half:** red wire to the switch's COM lug. Black wire: solder a berg pin to its end
   (heat-shrink): it goes into the top − rail.
4. **D1:** the stripe end is the cathode (K). Solder the other leg (anode, A) to the switch's NO lug.
   Solder half of an F-F jumper (cut it in the middle) to the cathode, keeping the female end.
   Heat-shrink both joints.
5. Check D1 with the multimeter's diode setting: red probe on the anode, black on the cathode reads
   about 0.15 to 0.35. Swapped round, it reads "1" or OL.
6. Battery unplugged, switch off: put a berg pin in **TP26** and push D1's jumper onto it. Push
   J2's black-wire pin into **TN22**.
7. Beep test: top + rail to top − rail: **silent**.
8. Plug J1 and J2. DC volts from the top + rail to the top − rail:
   - switch off: about 0 V
   - switch on: **5.0 to 5.4 V** (the diode drops little with nothing connected)

   Above 5.4 V: switch off and re-check the trimmer (1.2 step 4).
9. Switch off.


## 1.4 The battery feeds the CYD

![The battery feeds the CYD through P1](../generated/bringup/b1-3-cyd.svg)

Schematic, power:

![The battery feeds the CYD through P1: power schematic](../generated/bringup/b1-3-cyd-power.svg)

Wiring table, every wire: [b1-3-cyd](../generated/bringup/b1-3-cyd.md)

### a. Connect

1. The CYD runs the normal dashboard firmware (page 0, step 0.6.4), so you can see it working.
2. **Unplug the CYD's USB cable.** Switch off.
3. P1 cable: VIN pin into **TP29**, GND pin into **TN30**. Check the marks you made in page 0.
4. Beep test from the P1 cable's VIN pin to the top + rail: beep. GND pin to the top − rail: beep.
5. Plug the cable into P1.

### b. First power

Switch on. The CYD should start as it does on USB. If the screen stays dark or flickers, switch
off at once and note what you saw.

### c. Under load

Set the backlight to full and let WiFi connect. DC volts from TP29 to TN30 (the CYD's input):
**4.6 V or more** (the design expects about 4.8 V). Leave it running for 10 minutes. Then check:

- It didn't restart: in the web console, **System Info** uptime is over 10 minutes.
- The switch, the diode and the battery aren't warm.

If it restarted: note the voltage. The fix is the 100 µF capacitor the design already plans (not
bought yet).

### d. Screen asleep (does the charger switch off?)

Settings: the shortest screen sleep. Wait 5 minutes with the screen asleep, then touch it. It should
wake straight away, with uptime still counting. If the CYD was off or restarted, the charger switches
off at low load: note it and stop here.

### e. Charging while running

Plug a USB phone charger into the charger module's USB-C port through the USB meter. Note the
charging current. The CYD must not restart (check uptime). If it does, the rule becomes "charge
with the station off". Unplug the phone charger.

### f. USB and battery together (the one exception)

With the CYD running on the battery, plug the computer's USB into the CYD **through the USB meter**.
The meter must show current flowing (more than 0.05 A): the computer then supplies the CYD, and D1
keeps it out of the charger. If it shows 0.000 A, unplug USB at once and note it. Then unplug USB.


## 1.5 Battery level: the INA219

![INA219 battery level on the I2C rows](../generated/bringup/b1-4-ina.svg)

Schematic, power:

![INA219 battery level on the I2C rows: power schematic](../generated/bringup/b1-4-ina-power.svg)

Schematic, signals:

![INA219 battery level on the I2C rows: signals schematic](../generated/bringup/b1-4-ina-signals.svg)

Wiring table, every wire: [b1-4-ina](../generated/bringup/b1-4-ina.md)

The INA219 measures only the battery's voltage here. It's wired through R2 (1 kΩ), so a slip can't
short the battery.

### a. Prepare

1. Solder header pins to the INA219, pins pointing up (jumpers plug onto them). Beep test each pin
   to its pad: beep. Each pin to its neighbour: silent.
2. Look at the A0 and A1 pads: no solder bridge (that keeps its address at 0x40).
3. **Unplug J1** (the tap is live whenever the battery is plugged in, even with the switch off).
   Solder one leg of R2 to the charger's B+ pad, next to the J1 wire. Solder half of an F-F jumper
   to R2's other leg. Heat-shrink both.
4. Resistance from the charger's B+ pad to the jumper's end: **0.95 to 1.05 kΩ**.

### b. Wire it

Switch off, USB unplugged.

1. Unplug the CYD's own cable from the BME280. Push four berg pins into **BP52, BN53, A46, A40**
   and put the cable's ends on them, **matched to the labels printed next to CN1** (not by colour):
   3.3V → BP52, GND → BN53, IO27 → A46, IO22 → A40.
2. BME280, four M-F jumpers (female end on the module): VIN → **BP57**, GND → **BN58**, SDA → **E46**,
   SCL → **E40**.
3. INA219, four M-F jumpers: VCC → **BP36**, GND → **BN37**, SDA → **C46**, SCL → **C40**.
4. R2's jumper onto the INA219's **VIN−**. An F-F jumper from **VIN+** to **VIN−**.
5. Ground link (bench only): an F-F jumper with a berg pin in each end, from **TN16** to **BN34**.

### c. Check before power

| Probe on | Probe on | Expected |
|---|---|---|
| Bottom + rail, right half | Bottom − rail | silent (3.3 V not shorted) |
| Top + rail | Top − rail | silent |
| Column 46 | Column 40 | silent (SDA and SCL apart) |
| Top − rail | Bottom − rail | beep (the ground link) |

### d. Test

1. Switch **off**. Plug in J1. Plug the CYD into USB (it runs `hwtest`; flash it again if you put
   the dashboard back: `pio run -e hwtest -t upload`). Then `pio device monitor`.
2. Expected:

   ```
   HWTEST i2c_scan PASS found: 0x40 0x76
   HWTEST bme280 PASS ...
   HWTEST ina219 PASS 3.912 V (LiPo 3.0-4.25 V)
   ```

3. DC volts at the charger's B+ and B− pads. It must agree with the `ina219` line to within **0.05 V**.

**If it fails:**
- `ina219 SKIP`: check the INA219's SDA, SCL, VCC and GND jumpers, and that its A0/A1 pads are open.
- `ina219 FAIL 0.000 V`: the R2 jumper or the VIN+/VIN− link is loose, or J1 is unplugged.
- `i2c_scan FAIL unexpected`: an address bridge on the INA219.

When it passes, flash the dashboard back (`pio run -e cyd -t upload`).


## Readings to record

| Reading | Value |
|---|---|
| Battery on arrival (V) | |
| CHG OUT+ set to (V); after 2 min with nothing connected | |
| 5 V rail, switch on, nothing connected (V) | |
| CYD input on the battery at full backlight (V), restarts in 10 min | |
| Screen asleep 5 min: still running? | |
| Charging while running: current (A), restart? | |
| USB and battery together: USB meter current (A) | |
| R2 (kΩ) | |
| `ina219` reading vs multimeter (V) | |
