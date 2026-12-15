# Extractor Nag

A small box that sits on a cooker hood, notices cooking from the air, and nags when
the extractor fan is off. It nags with a light and a screen only, no sound.

<!-- TODO: one or two sentences in my own words on the problem and who it is for. Cite [1]. -->

![The finished box](docs/images/step12-box-front.jpg)

> CASA0016 coursework, work in progress.

## Contents

- [Concept](#concept)
- [Design](#design)
- [Bringing it together](#bringing-it-together)
- [The code](#the-code)
- [Test scripts](#test-scripts)
- [Results](#results)
- [Demo](#demo)
- [Room for Progress](#room-for-progress)
- [References](#references)
- [Acknowledgements](#acknowledgements)

## Concept

<!-- TODO: motivation and the work of others (the report needs both). -->

## Design

<!-- TODO: flowchart of the states, then docs/svg/architecture.svg -->

| # | Block | What it does |
| :-: | ----- | ------------ |
| 1 | Sensing | SGP30 reads TVOC (fumes), the humidity board reads RH and temperature (steam), and the MPU-6500 accelerometer feels the hood vibrate (fan). |
| 2 | Device | An MKR WiFi 1010 learns the room's normal air, decides whether someone is cooking and whether the fan is on, and drives the NeoPixel stick and the OLED. |
| 3 | Network | One JSON reading every 10 s, and on every state change, over WiFi and MQTT. The nag never waits for WiFi. |
| 4 | Dashboard | Telegraf on my Raspberry Pi stores the readings in InfluxDB and Grafana shows them ([dashboard JSON](docs/grafana/extractor-nag-dashboard.json)). |

### How it decides

- **Cooking** means TVOC is more than 200 ppb above its baseline AND humidity is more than 5 % RH above its baseline. Sanitiser alone or steam alone is not enough.
- **Fan on** means the vibration is above 8 mg for 5 readings in a row, and off again after 3 readings below 6 mg, so a knock on the hood does not count.

### States

| State | When | Light | Screen |
| ----- | ---- | ----- | ------ |
| WARMING UP | after power-on, while the baselines are learned | one blue LED blinking | WARMING UP |
| AIR OK | nothing happening | one dim blue LED | AIR OK |
| NOTICED | cooking just detected, no fan yet (grace period) | one dim blue LED | COOKING? |
| COOKING | cooking and the fan is running | steady green | FAN ON |
| FAN OFF | cooking and no fan: the nag | amber pulse | FAN OFF |
| MUTED | button pressed, until this cook ends | one dim blue LED | MUTED |

## Bringing it together

### What you need

| Part | Qty |
| ---- | :-: |
| Arduino MKR WiFi 1010 | 1 |
| Pimoroni SGP30 air quality breakout (PIM480) | 1 |
| Humidity and temperature breakout (TI HDC10xx) | 1 |
| MPU-6500 accelerometer breakout | 1 |
| Adafruit NeoPixel Stick, 8 LEDs (RGB) | 1 |
| 0.96" I2C OLED, SSD1306, 128x64 | 1 |
| Latching push button, panel mount (16 mm) | 1 |
| Stripboard, two female header strips for the MKR, jumper wires | 1 |
| 10 x 3 mm magnets | 4 |
| 3D printed box (base and lid) | 1 |

### Wiring

<!-- TODO: schematic in docs/svg -->

| Part | Connection |
| ---- | ---------- |
| SGP30, humidity board, MPU-6500, OLED | I2C: SDA to pin 11, SCL to pin 12, power from VCC (3.3V), GND |
| NeoPixel stick | 5V, GND, DIN to pin 6 |
| Mute button | pin 4 and GND (internal pull-up) |

I2C addresses: SGP30 0x58, humidity 0x40, MPU-6500 0x68, OLED 0x3C.

Everything logic-side runs on 3.3V, since the MKR1010's pins aren't 5V tolerant.

![Inside the box](docs/images/step12-box-inside-wiring.jpg)

### The box

The box is 3D printed in two parts, a base and a lid, about 105 x 76 mm. The files are in
[`docs/enclosure/box_v4`](docs/enclosure/box_v4): the two STL files, the part sizes I
measured ([`parts-dimensions.md`](docs/enclosure/box_v4/parts-dimensions.md)) and the print
settings ([`printing.md`](docs/enclosure/box_v4/printing.md)).

| Side vent over the air sensors | USB cut-out | Back, with the four magnet pockets |
| :-: | :-: | :-: |
| ![Side vent](docs/images/step12-box-side-vents.jpg) | ![USB side](docs/images/step12-box-usb-side.jpg) | ![Back](docs/images/step12-box-back-magnet-pockets.jpg) |

<!-- TODO: say which front panel file I printed, and add a photo of the box on a hood. -->

### Putting it together

<!-- TODO: numbered steps -->

## The code

The main sketch is in `src/extractor_nag`, split into tabs:

| File | Purpose |
| ---- | ------- |
| `extractor_nag.ino` | settings, shared variables, `setup()` and `loop()` |
| `air.ino` | SGP30 (TVOC) and humidity/temperature readings |
| `fan.ino` | accelerometer: is the hood fan running? |
| `state.ino` | baselines, cook start and end, and the current state |
| `button.ino` | latching mute button |
| `lights.ino` | NeoPixel stick: blue dot, amber pulse, steady green |
| `screen.ino` | OLED: one big word, a bar and one small line |
| `connections.ino`, `RGBLED.ino` | WiFi, MQTT and the status LED (adapted from the CASA0014 workshop code [TODO ref]) |

### Setting it up

1. Install the libraries from the Library Manager: WiFiNINA, PubSubClient, Adafruit SGP30,
   Adafruit SSD1306, Adafruit GFX and Adafruit NeoPixel.
2. Copy `arduino_secrets.example.h` to `arduino_secrets.h` and add your WiFi and MQTT
   details (it's git-ignored).
3. Upload.

## Test scripts

Built up one step at a time, so each part was proven before the next was added
(see [`tests`](tests)):

| # | Script | Proves |
| :-: | ------ | ------ |
| 1 | [`i2c_v1_scan`](tests/i2c/i2c_v1_scan) | the board can see each I2C part |
| 2 | [`sgp30_v1_read`](tests/sgp30/sgp30_v1_read) | the SGP30 reads TVOC and reacts to hand sanitiser |
| 3 | [`neopixel_v1_states`](tests/neopixel/neopixel_v1_states) | the stick shows the nag colours |
| 4 | [`accel_v1_vibration`](tests/accel/accel_v1_vibration) | the accelerometer tells fan on from off, and from a knock |
| 5 | [`humidity_v1_read`](tests/humidity/humidity_v1_read) | the humidity board reads RH and temperature |
| 6 | [`all_v1_three_sensors`](tests/combined/all_v1_three_sensors) | all three sensors on one bus, with the fan rule |
| 7 | [`oled_v1_states`](tests/oled/oled_v1_states) | the OLED shows each state |
| 8 | [`button_v1_mute`](tests/button/button_v1_mute) | the mute button, with debounce |
| 9 | [`nag_v1_offline`](tests/combined/nag_v1_offline) | the full nag without WiFi |
| 10 | [`mqtt_v1_hello`](tests/mqtt/mqtt_v1_hello) | WiFi and an MQTT round trip |
| 11 | [`nag_v2_mqtt`](tests/combined/nag_v2_mqtt) | the nag publishing readings over MQTT |

The results of each test are in [`tests/README.md`](tests/README.md).

## Results

Desk tests so far, with a 40 mm fan, hand sanitiser and breath (30 Nov):

| Test | Result |
| ---- | ------ |
| Sanitiser alone | TVOC peaked at 14,758 ppb, humidity rose 3 points: no nag |
| Breath alone | humidity went from 48 to 82 %, TVOC stayed flat: no nag |
| Fan on, hands off | 13 to 19 mg, against 4 to 5 mg idle |
| Hard knock (293 mg) | ignored by the fan rule |

![Grafana dashboard](docs/images/step10-grafana-dashboard.png)

<!-- TODO: real cooks (detection, false alarms, recovery time with fan on vs off) and current draw per state. -->

## Demo

<!-- TODO: video and photos -->

## Room for Progress

### Known limitations

### Next steps

## References

<!-- Harvard style in the report. Add every datasheet, library and source as you use it. -->

## Acknowledgements

- **Base code:** WiFi/MQTT connection handling adapted from the CASA0014 workshop
  sketch by Duncan Wilson, as reused in my own CASA0014 project.
- **AI assistance:** TODO, say what it was used for.
# casa0016-xnag
