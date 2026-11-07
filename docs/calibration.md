# Open and closed calibration

From the normal measurement screen, hold the encoder button for two seconds
to enter **Calibration**. If a control field is selected, hold once to return
to the normal screen, then hold again to enter calibration.

Rotate either direction to choose **Open circuit**, **Closed circuit**, or
**Back**. A short press starts the selected calibration. Leave the tips open
for open calibration, or connect them together for closed calibration.

The OLED shows the calibration type, frequency, U/I vector magnitudes,
measurement count, and current step. Both procedures automatically visit
**100 Hz, 1 kHz, and 10 kHz**, with **1 V excitation and offset disabled**.
For every frequency the firmware:

1. Discards two settling measurements at unity gain on both paths.
2. Checks the connection: open requires high U and low I; closed requires
   high I and low U. A wrong connection or an overloaded path stops the run.
3. Selects a gain for the weak path (up to 1000), then discards two more
   settling measurements.
4. Rechecks the connection for each of eight measurements and averages their
   complex impedances. These use unfiltered, gain-compensated, phase-corrected
   U/I vectors, so old low-pass-filter history does not enter calibration.
5. Saves that frequency's result before advancing to the next frequency.

An error screen explains which connection is expected or reports a flash-write
failure. Press to return to the menu and retry. Hold during a run to cancel
and leave the menu. The previous frequency, range/autorange, excitation
amplitude, and offset are restored after completion, error, or cancellation.
Frequencies already saved remain saved when a later step is cancelled or fails.
Open calibration preserves the closed values, and vice versa.

The existing console commands now run the same complete procedures:

```text
calibrate o        # open, all three frequencies
calibrate c        # closed, all three frequencies
calibrate cancel
```

Other measurement-setting commands are ignored while calibration is active.

`src/app/calibration.h` contains the configurable measurement count and
connection-check thresholds:

- `CALIBRATION_MEASUREMENTS_COUNT`: 8 accepted impedances per frequency.
- `CALIBRATION_SETTLING_MEASUREMENTS`: 2 measurements after switching.
- `CALIBRATION_HIGH_MIN_CODES`: 1,000,000 demodulated ADC codes on the high path.
- `CALIBRATION_LOW_MAX_RATIO`: low/high magnitude at most 0.02.
- `CALIBRATION_MAX_VECTOR_CODES`: raw demodulated magnitude at most 4,100,000.

These vector magnitudes are not raw waveform peak values or physical volts/amps.
The limits can be adjusted to the actual analog front end. A zero-current or
non-finite impedance cannot be saved as an open calibration.

## Flash layout and startup

`calibration_storage.c` manages the persistent records, and
`drivers/calibration_flash.c` handles the STM32 flash operations. The linker
reserves the **last 4 KB** of the STM32G431CB's 128 KB flash:

| Area | Addresses | Use |
| --- | --- | --- |
| Firmware | `0x08000000`–`0x0801EFFF` | Application and any future front-of-flash bootloader allocation |
| Calibration slot A | `0x0801F000`–`0x0801F7FF` | Bank 1, page 62 |
| Calibration slot B | `0x0801F800`–`0x0801FFFF` | Bank 1, page 63 |

No calibration bytes are emitted into the application ELF/HEX/BIN. The flash
driver accepts only these two slots and checks the linker reservation against
the device's actual flash size before erasing/programming. It never erases a
firmware or front-of-flash bootloader page.

A future bootloader and its update/erase routine **must reserve the same last
4 KB**. A mass erase will remove calibration. This change does not install a
bootloader or relocate the application vector table; a bootloader's own
application partition and vector relocation must be configured when one is added.

Each record contains a magic number, format version, payload size, sequence,
all three sets of complex open/closed impedances and phase offsets, validity
bits, CRC32, and a final commit marker. The other slot is erased for each update;
the newest valid slot remains intact until the replacement is verified. The
commit doubleword is written last. An interrupted write, wrong magic/version,
CRC mismatch, invalid validity bits, NaN/infinity, or implausible payload is
rejected. Startup selects the newest valid record, or uses the original defaults
(`Zopen=1e9`, `Zshort=0`, phase offsets zero) when neither slot is valid.

## Verification

Build and run the Linux host tests independently of the Arm firmware:

```sh
cmake -S tests -B build/host-tests -G Ninja
cmake --build build/host-tests
ctest --test-dir build/host-tests --output-on-failure
```

The tests exercise the production calibration workflow, flash driver with a
simulated STM32 address map, and encoder FSM. They cover both three-frequency
procedures, invalid connections, interrupted doubleword writes, CRC/payload
corruption, sequence rollover, protection of firmware/bootloader addresses,
cancellation/menu navigation, and the ADC ISR's 8000-sample integration without
32-bit overflow. They do not replace a physical open/short calibration on the board.
