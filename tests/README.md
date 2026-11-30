# Tests

Incremental test sketches for Extractor Nag. Each proves one thing before the next part is added.

| # | Test | Purpose | Result |
|---|------|---------|--------|
| 1 | `i2c/i2c_v1_scan` | The MKR can see each I2C part at its address | |
| 2 | `sgp30/sgp30_v1_read` | SGP30 gives TVOC and eCO2, and reacts to hand sanitiser | Works: baseline 0-2 ppb, sanitiser peak 41,038 ppb, fast decay |
| 3 | `neopixel/neopixel_v1_states` | The stick shows the three nag states: off, amber pulsing, green steady | Works on the Uno after switching to NEO_GRB (stick is RGB); NEO_GRBW gave a 4-LED repeating colour pattern |
| 4 | `accel/accel_v1_vibration` | The accelerometer can tell the fan on from off, and from a knock on the table | Works: off ~4 mg, on 43-54 mg, knock one 133 mg spike |
| 5 | `humidity/humidity_v1_read` | Humidity board: reads the chip ID, then temperature and RH | Works after swapping SCL/SDA wires (board order is Vdd, SCL, SDA, GND): ~24.7 C, 49 % RH |
| 6 | `combined/air_v1_sgp30_humidity` | SGP30 and humidity board together, with humidity compensation; sanitiser vs steam | Not run: replaced by test 7 |
| 7 | `combined/all_v1_three_sensors` | All three sensors on one bus, one line per second, fan rule with two thresholds | Works: all three read together (MPU-6500, TI HDC10xx). Sanitiser: TVOC to 14,758 ppb, RH +3 points. Breath (moisture): RH 48 to 82 %, TVOC flat; hot water still to do. Fan on 5 V hands-off 13-19 mg vs 4-5 mg idle. Rule on >8 mg x5, off <6 mg x3: holds steady and ignores a 293 mg knock |
| 8 | `oled/oled_v1_states` | OLED shows each nag state: big word, bar, small line | Works at 0x3C on the Uno, all five screens shown |
| 9 | `button/button_v1_mute` | Mute button on pin 4 with debounce; toggles MUTED on the OLED; shows if the button is momentary | Works, no double counts. Button is latching, so every change counts as one push |
| 10 | `combined/nag_v1_offline` | First full nag, no WiFi: states, baseline, fan rule, light, OLED, mute, bad-reading guard | |
| 11 | `mqtt/mqtt_v1_hello` | MKR joins WiFi, connects to the broker, publishes hello every 5 s and receives it back; reconnects after a drop. Needs its own git-ignored `arduino_secrets.h` | Works: round trip every 5 s, also seen on my Pi |
| 12 | `combined/nag_v2_mqtt` | The nag plus MQTT: JSON reading every 10 s and on every state change to .../extractor-nag/data; keeps nagging offline and retries every 30 s. Needs its own git-ignored `arduino_secrets.h` | Works: full cook cycle published, every state seen on my Pi (30 Nov) |

## Wiring
- **I2C (all sensors and the OLED)**: SDA to pin 11, SCL to pin 12, power from VCC (3.3V)
