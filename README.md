# BME280 dashboard with LVGL and FreeRTOS

A small touch screen dashboard for a BME280 sensor (temperature, humidity, pressure).
It shows the live values, a chart of the last 120 samples and an alarm when the room gets too warm or too humid.
A settings screen lets you change the alarm limits, the sample interval and °C/°F.

I don't have a display or a BME280 here yet, so right now the whole thing runs **on the PC**:
FreeRTOS runs with its POSIX port, LVGL draws into an SDL window, and the sensor is a simulated BME280.
The simulation works at the register level, so my driver can't tell the difference from the real chip.
The plan is to move it to an ESP32 with a 3.5" SPI display. Only the board file and the display port should need to change for that.

![dashboard](docs/dashboard.png) ![settings](docs/settings.png)

*Left: the simulated heater is on, so the room is at 34.8 °C and the temperature alarm is on. Right: the settings screen.*

## How it is built

```
 sensor task (prio 3) ──queue──► ui task (prio 2)      LVGL, display, touch
          │                                     
          └──────────────queue──► logger task (prio 1)  one CSV line per sample
```

- **Sensor task.** Reads the BME280 in forced mode every 0.5 to 5 s. It uses `vTaskDelayUntil` so the interval doesn't drift. It also checks the alarm limits, with hysteresis so the alarm doesn't flicker at the limit. If three reads in a row fail, it runs the init again.
- **UI task.** The only task that calls LVGL, because LVGL isn't thread safe. It takes new samples from its queue and then runs `lv_timer_handler()`.
- **Logger task.** Prints CSV. On a board this would go out over UART.
- **Queues.** The UI queue holds only 4 samples. If the UI falls behind, the oldest sample is dropped, so the sensor task never blocks.
- **Settings.** One struct protected by a mutex. The UI writes it and the sensor task reads it. Both copy the whole struct, so nobody ever sees half an update.

## The BME280 driver

`src/sensor/bme280.c` is plain C with no OS and no LVGL in it, so it can go onto an MCU as it is.
You give it a read function, a write function and a delay function.
It uses the integer compensation formulas from the Bosch datasheet, so no float is needed on the MCU.
The tricky part was the humidity calibration: H4 and H5 are signed 12-bit values that share register 0xE5.

`src/sensor/bme280_sim.c` is the fake chip. It has the same register map (chip ID, calibration area, ctrl/status, data registers).
It also reports "measuring" in the status register for a short time, like the real chip.
To produce raw ADC values for a given temperature, it does a binary search over the compensation function.
This works because the function is monotonic.

## Tests

The driver tests use [Unity](https://github.com/ThrowTheSwitch/Unity) (19 tests). The full app is checked by a Python script that runs the headless build and reads its CSV log.

| | |
|---|---|
| Datasheet example | 25.08 °C and 100653 Pa, exact match |
| Integer vs. float formulas | worst case 0.007 °C, 0.49 Pa, 0.006 %RH |
| Driver against the simulated chip | 5 cases from −10 to 60 °C |
| Error cases | no chip, wrong chip ID (BMP280), failed read or write of each register the driver uses, stuck in measuring |
| Full app, headless | interval holds within 3 ms; alarm turns on above 30 °C and stays on |

The requirements are listed in [docs/requirements.md](docs/requirements.md), and each one is linked to its test.
The `linux` job in CI builds everything and runs all tests on every push. It also keeps the screenshots and the CSV log as an artifact.

### Coverage

The `coverage` job in CI builds everything with gcov, runs all tests and makes a report with gcovr. The summary shows on the run page, and the full HTML report is uploaded as an artifact. The job fails if line coverage drops below 90 %. Only my own code in `src/` is measured, not LVGL, FreeRTOS or Unity.

| | Lines | Branches |
|---|---|---|
| BME280 driver (`bme280.c`) | 100 % | 100 % |
| Whole project | 93.5 % | 74.5 % |

Most of what isn't covered is in `main.c` (argument errors) and in the settings screen callbacks, which only run when someone moves a slider. Touch input isn't simulated in the tests yet.

To make the report locally (needs `pip install gcovr`):

```
./tools/coverage.sh        # report in coverage/index.html
```

## Build and run

Linux (or WSL), needs `cmake`, a C compiler and `libsdl2-dev`. FreeRTOS and LVGL are downloaded by CMake.

```
cmake -S . -B build
cmake --build build
./build/dashboard                    # window, click the gear for settings
./build/dashboard --heater 10        # start with the room heating up
ctest --test-dir build               # tests
```

The settings screen has a "simulated heater" slider. It warms up the simulated room with a time constant of a few seconds, so you can watch the alarm come on.

## Versions

- LVGL 9.3.0
- FreeRTOS kernel 11.2.0 (GCC_POSIX port, heap_4)
- 480 × 320 display, the size of a typical 3.5" ILI9488 / ST7796 panel

## What's not done yet

- **Real hardware.** Next step is an ESP32 with a 480 × 320 ILI9488 or ST7796 display and a real BME280 over I2C. Then I can replace the simulation with real numbers.
- **Saving settings.** Settings aren't stored yet. On the device I'd write them to flash a few seconds after the last change.
- **Chart time axis.** The chart has no labelled time axis, only "last 120 samples".
