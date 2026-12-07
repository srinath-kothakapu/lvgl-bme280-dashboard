# Requirements

Every requirement has at least one automated test, and CI runs all of them on every push. The C tests use Unity, and each test name starts with its requirement ID.

| ID | Requirement | Test |
|----|-------------|------|
| R1 | The integer compensation gives the same result as the worked example in the Bosch datasheet (25.08 °C, 100653 Pa). | `test_bme280.c` → `test_R1_*` |
| R2 | The integer compensation stays within 0.01 °C, 2 Pa and 0.1 %RH of the floating point formulas from the datasheet. | `test_bme280.c` → `test_R2_*` |
| R3 | Calibration bytes read from the chip are unpacked correctly, including the signed 12-bit H4/H5 that share register 0xE5. | `test_bme280.c` → `test_R3_*` |
| R4 | Init + forced-mode read through the register interface returns the temperature, humidity and pressure the chip "sees" (±0.02 °C, ±0.1 %RH, ±3 Pa). | `test_bme280.c` → `test_R4_*` |
| R5 | A missing chip, a wrong chip ID, a failed read or write of any register the driver uses and a chip stuck in "measuring" are each reported as an error. The driver works again after a bus error. | `test_bme280.c` → `test_R5_*` |
| R6 | The running app logs one valid sample per interval with plausible values. | `check_app.py` |
| R7 | The sample interval set in the settings is kept without drift (±10 ms). | `check_app.py` |
| R8 | The temperature alarm turns on only above the limit and doesn't flicker (0.5 °C hysteresis). | `check_app.py` |
| R9 | The headless build can save both screens as images (used for the screenshots in this folder). | `check_app.py` |

Not covered by automated tests yet: touch input on the settings screen.
