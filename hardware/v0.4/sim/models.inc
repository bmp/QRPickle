* Diode models written from datasheet values (no third-party model files).
* 1N5819: fitted to the WORST-CASE forward voltage in the onsemi/Vishay datasheets:
*   VF max 0.60 V at 1 A and 0.90 V at 3.1 A  ->  N=1.5, RS=0.122, IS=4.4u (also overstates leakage)
.model D1N5819 D(IS=4.4u N=1.5 RS=0.122 BV=40 IBV=1m)
* Small-signal diode on ZS-042 RTC boards (1N4148-class, assumed): VF ~0.6 V at 1 mA (datasheet curve)
.model DSIG D(IS=2.5n N=1.75 RS=0.57 BV=75)
