# Test log

Dated evidence for the report's evaluation section. One row per test.

| Date | Step | What I tested | What I saw | Photo |
|---|---|---|---|---|
| 2026-11-25 | 2 | SGP30 header soldered, wired to Uno R3 (5 V, A4/A5) | Sensor found by the step 3 sketch; I2C scan skipped | |
| 2026-11-25 | 3 | SGP30 baseline in lab air, 1 reading/s | TVOC 0-2 ppb, eCO2 400-403 ppm | |
| 2026-11-25 | 3 | Hand sanitiser held ~10 cm away, then removed | Peak TVOC 41,038 ppb, eCO2 57,330 ppm (near the 60,000 ceiling). Fell to 3,700 ppb within 7 s of the first logged line. Time to peak and return to baseline not captured. | [setup](images/step03-sgp30-sanitiser-test.jpg), TODO plotter screenshot |
| 2026-11-25 | 5 | MPU accelerometer on Uno, 40 mm 5 V fan resting on the breadboard, 1 s std-dev windows | Off ~4 mg; fan on 43-54 mg (~12x off). One knock on the table: a single 132.8 mg window, back to 4.6 mg the next second. Knock is higher than the fan but lasts one window; the fan stays high. Fan was held by hand against the breadboard, so hand movement may add to the 'on' reading: recheck with the fan resting, not held. | [setup](images/step05-accel-fan-test.jpg) |
| 2026-11-25 | 4 | Humidity board on Uno (3.3V, A4/A5, 5 V pull-ups off), SHT21-family commands | Read -46.8 C / -6.0 % every second: the formula applied to a raw value of 0. Chip answered at 0x40 but sent zeros. | |
| 2026-11-25 | 4 | Rewrote sketch to read the chip ID first | Every read 0xFFFF (nothing answering). Zeros then ones on the same chip pointed to wiring, not the chip. Board pin order is Vdd, SCL, SDA, GND (SCL first, unlike most boards). | |
| 2026-11-25 | 4 | Swapped the SCL and SDA wires, no code change | Works: about 24.7 C and 49 % RH in the lab; RH rose to 65 % within 6 s (cause not recorded). Chip ID not yet recorded. Lesson: check the board's own pin labels, not the usual order. | [wired](images/step04-humidity-wired.jpg) |
| 2026-11-30 | 8a+8b | All three sensors in one sketch (`all_v1_three_sensors`), all on 3.3 V, 40 mm fan switched on twice. Board: TODO confirm Uno or MKR | Works: one line per second with TVOC, RH, temp, vibration and fan flag. Start line: MPU WHO_AM_I = 0x70 (so the chip is an MPU-6500, not a 9250); humidity chip identified as TI HDC10xx. Idle: TVOC 0-10 ppb, 43-46 % RH, 25.5 C, vibration 4-5 mg with single windows of 8-13 mg. Fan on: 16-40 mg, lower than the 43-54 mg on 25 Nov (that fan was hand held), with dips to 12-13 mg. Problem: with one 15 mg threshold the fan flag dropped to 0 while the fan was still running. Fix: two thresholds (on above 12 mg for 3 windows, off below 8 mg for 3 windows); not yet re-run. Sanitiser and hot water cases not yet done. | TODO photo |
