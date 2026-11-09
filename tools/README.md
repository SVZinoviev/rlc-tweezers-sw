# Live vector analyzer

Run the graphical app with the same Python dependencies as the ADC capture tool:

```sh
python3 -m pip install -r tools/requirements.txt
python3 tools/measurement_gui.py --port /dev/ttyACM0
```

Tk is also required. On Debian/Ubuntu, install `python3-tk` if `tkinter` is
missing. Close other serial monitors before starting.

1. Select the port, baud rate, manual range (1–7), and excitation frequency
   (100 Hz, 1 kHz, or 10 kHz). The range menu shows both PGA gains.
2. Select **meas-log** or **Raw ADC** as the data source, the statistics window
   (2–10,000 measurements, default 500), and reference resistor (default 1,600 Ω).
   Set **Excitation [0–4095 DAC p-p]** from 0 to 4,095 (default 2,730).
   Enable **PGA/ADC noise (MUX off)** to capture with both PGA inputs disconnected.
3. Press **Start**. The app stops any old logging, waits for it to finish, sends
   `mux on` (normal) or `mux off` (noise) and waits for device confirmation, then
   applies `amplitude <code>` and waits for confirmation before sending
   `range <n>` and `freq <Hz>`. Firmware must support MUX and amplitude commands.
   In console-vector mode it starts
   `meas-log 4294967295`; in raw mode it repeatedly requests `adc-raw i <count>`
   and `adc-raw u <count>`, keeping `meas-log` disabled.
4. Each measurement enters the rolling window and updates the values and visible
   plots. Hidden tabs render the latest data when selected. Settings are locked
   during acquisition; stop and restart to change them and begin fresh statistics.
5. **Stop** sends `meas-log 0` and closes the port, retaining the captured window.
   Closing the app also requests logging to stop. Range/frequency remain selected
   on the device, as do the selected MUX state and amplitude. Transport errors stop acquisition
   and appear in the status bar.

The **Vectors** tab plots U, I, and complex Z separately on Re/Im axes, with the
rolling cloud, mean, and latest vector from the origin. U and I use separate scales
so a small current remains visible. The coordinates are equivalent ADC values,
not volts or amperes. Console vectors already include firmware gain and phase
correction; raw vectors get their gain correction in Python. Host open/short
calibration corrects Z after forming the U/I ratio. U/I vectors and their phase
statistics remain unchanged. U and I are acquired sequentially.

## Raw ADC source

Choose **Raw ADC**, set **ADC points/channel**, and press **Start**. The default
is 512 points per channel; valid counts are 32–1,024, divisible by eight. The
console firmware must support `adc-raw`. No firmware changes or flashing are
performed by the app.

The **Raw ADC** tab opens automatically and plots the latest I/U buffers and
their sine-plus-DC fits. Each title reports DC level, fitted peak amplitude,
residual RMS, R², and number of points within 0.5% of the signed ADC rails. The
time axis starts independently for each channel, using `sample_rate = 8 × f`.
The buffers are sequential acquisitions, not simultaneous traces.

The ADS127L11 selects native digital filters for each excitation frequency.
With the board's 20.48 MHz ADC clock, the physical DRDY rate equals the returned
sample rate. No software filtering or decimation is performed:

| Excitation | ADC/returned sample rate | Native filter | Approximate −3 dB cutoff |
| --- | --- | --- | --- |
| 10 kHz | 80 ksps | Wideband, OSR128 | 33.0 kHz |
| 1 kHz | 8 ksps | SINC4+SINC1, OSR40 | 3.54 kHz |
| 100 Hz | 800 sps | SINC4+SINC1, OSR400 | 354 Hz |

The native low-rate filters have wider bandwidths than the former software
filters (approximately 1.2 kHz/120 Hz). Open-input hardware tests showed
comparable IQ noise. The ADC clock, SPI rate, and eight-sample I/Q references
remain unchanged. Each 100 ms IQ measurement uses 80, 800 or 8000 ADC outputs.

Each I/U capture retains the existing delay after PGA/MUX switching and discards
the initial SPI pipeline value. ADC digital-filter startup latency is handled
by the converter. Analog channel settling is separate; raw buffers can still
contain a DC settling tail. Every subsequent native ADC output is stored and
integrated directly, so `adc-raw` buffers match the points used by firmware I/Q.

The **Raw ADC** tab shows native ADC-filter outputs before software calibration.
Their fitted amplitudes and phases include the selected ADC filter's response.
The common filter response cancels in settled U/I ratios; individual channel
vectors are not compensated for it. Noise RMS and distributions describe the
native filter bandwidth. Near-rail checks describe the returned points and
cannot exclude converter clipping before its internal digital filter.

At the configured eight samples per excitation period, Python fits
`ADC[n] = a sin(2πn/8) + b cos(2πn/8) + DC` using
[least squares](https://numpy.org/doc/stable/reference/generated/numpy.linalg.lstsq.html).
It constructs the firmware-convention vector `(a + jb)/2`, then divides each
channel by its PGA gain from the selected range. The DC fit prevents constant
offset from contaminating the fundamental vector. These vectors feed the same
complex impedance, R/C/L/Q/D, histograms, and jitter analysis as console vectors.
One completed I/U pair contributes one statistical observation. Raw waveform
buffers are retained only for the latest pair, keeping rolling-history memory
bounded independently of the ADC buffer size.

Near-rail captures stay visible but produce an undefined vector for that channel
and undefined impedance. A perfectly flat current buffer gives exactly zero
current and undefined impedance. Small noisy currents can still give highly
variable impedance; assess the fit quality, residual noise, and rolling spread.

Relative phase relies on the same repeatable ADC acquisition origin relative to
excitation that the firmware's eight-point demodulator assumes. Verify the
hardware's start-gate synchronization when assessing phase accuracy. Constant
fixture impedance errors can be calibrated; random capture-start phase cannot
be removed by fixed compensation. Fitting each capture against an
unrelated phase origin would invalidate the relative-phase calculation.

**Export ADC CSV** saves the latest unmodified I/U points, fitted curves, sample
offset times, frequency, range, PGA gains, reference resistance, and Z calibration
standards. Raw points, fitted traces, and reconstructed U/I vectors stay unmodified.

```sh
python3 tools/measurement_gui.py --port /dev/ttyACM0 --source raw --samples 512
python3 tools/measurement_gui.py --demo --source raw --samples 128 --autostart
```

## Open/short impedance calibration

**Calibrate Z short** stores the complex impedance of the shorted fixture.
**Calibrate Z open** stores its open-circuit leakage admittance and displays the
corresponding complex `Zopen`. These replace the former U/I phase-offset controls.
Both operate on uncorrected, gain-normalized U/I data from the selected source.

1. Choose the source, frequency, and range. Use a window of at least five pairs.
   Range 4 starts with unity gain on both channels; select a range that avoids
   clipping on both standards.
2. Connect the short standard, start acquisition, collect at least five pairs,
   press **Calibrate Z short**, and stop.
3. Connect the open standard, start with the same settings, collect at least
   five fresh pairs, press **Calibrate Z open**, and stop. Either calibration order works.
4. Connect the DUT and start with the same settings. Both standards are recalled
   and used to correct every measured impedance and its R/C/L/Q/D parameters.

Each button averages the last five captures (`Z_CALIBRATION_COUNT`). Short
calibration averages `Rref × U/I`. Open calibration averages `I/(Rref × U)`;
admittance averaging remains valid when open-circuit current is exactly zero,
in which case `Zopen = ∞`. The strong channel must have an equivalent ADC peak
of at least 1,000 codes and dominate the other gain-normalized channel by 20:1.
For raw captures its R² must be at least 0.9. Clipping, invalid vectors, wrong
connections, and excessive standard variation are rejected. Common phase drift
that cancels in U/I does not invalidate a stable impedance standard.

The correction is the standard symmetric open/short model from
[Keysight's handbook, Appendix B](../docs/5950-3000.pdf):

```
Zm     = Rref × U/I
Zshort = mean(Rref × Ushort/Ishort)
Yopen  = mean(Iopen/(Rref × Uopen)) = 1/Zopen
Z      = (Zm − Zshort)/(1 − Zm × Yopen)
```

With neither standard, `Zshort = 0` and `Yopen = 0`, so readings are uncorrected.
A single captured standard applies short-only or open-only correction; both
are needed for complete open/short compensation. Near a denominator of zero,
corrected Z and derived parameters show N/A rather than plotting invalid values.
The displayed standard values remain available on the calibration status line.
U/I vectors, their histograms and angular jitter, and raw waveforms do not rotate
or change when Z calibration is applied. Z plots and Z statistics use corrected Z.

Standards are remembered **in app memory only**, separately by serial port (or
demo), source, frequency, range, reference resistor, MUX mode, and excitation
amplitude. Changing any of those
settings selects a matching profile; restarting the app clears them. Stop/Start
between standards and DUT prevents their statistics from mixing.
**Reset Z calibration** clears both standards for the current captured session's
profile and immediately restores uncorrected readings. No firmware phase commands
or flash writes are performed. This two-standard correction assumes a symmetric
error network; it does not independently determine arbitrary channel gain or
phase errors, which require a known load standard.

For a complete simulated workflow, enable Demo and select **Short**, **Open**,
then **RC DUT** under **Demo fixture**, using Stop/Start between fixtures. Demo data
includes complex short residual impedance and open leakage to exercise both buttons.

## Statistical views and impedance parameters

The **Distributions** tab shows Re/Im histograms for both channels with a normal
reference curve; the curve does not assert that the measurements are normally
distributed. Phase histograms show wrapped deviations from the circular mean,
including a U−I overlay. The table reports component means and sample standard
deviations, magnitude mean/spread, circular mean angle, and circular angular
standard deviation. Angular jitter uses
`sqrt(-2 ln |mean(exp(jφ))|)` in degrees, avoiding artificial jumps at ±180°.
Zero-magnitude vectors have no phase; a vanishing circular resultant has no
defined mean/jitter. The U−I statistic helps distinguish common phase drift from
relative phase noise.

The **Parameters** tab graphs the selected series/parallel R, C, L, together with
series reactance X, Q, and D over host elapsed time. The six readouts always show
the latest measurement. With `ω = 2πf`:

| Quantity | Calculation |
| --- | --- |
| Measured impedance | `Zm = Rref × U/I` |
| Corrected complex impedance | `Z = (Zm - Zshort)/(1 - Zm/Zopen) = Rs + jXs` |
| Series resistance/reactance | `Rs = Re(Z)`, `Xs = Im(Z)` |
| Series capacitance | `Cs = -1/(ωXs)` for `Xs < 0` |
| Series inductance | `Ls = Xs/ω` for `Xs > 0` |
| Parallel resistance | `Rp = 1/Re(1/Z)` |
| Parallel capacitance | `Cp = Im(1/Z)/ω` for capacitive impedance |
| Parallel inductance | `Lp = -1/(ω Im(1/Z))` for inductive impedance |
| Quality/dissipation | `Q = abs(Xs)/Rs`, `D = Rs/abs(Xs)` for passive impedance |

C and L are shown only for their matching reactance sign. Missing/undefined
values show **N/A**; ideal limits show **∞**. Negative resistance is retained,
with Q/D undefined. A zero current produces no impedance or derived parameters;
its U/I vectors still enter channel statistics. Gaps in parameter plots preserve
undefined measurements. Q and D use the usual nonnegative passive magnitudes,
which differ from the firmware's signed Q/D implementation.

The console stream does **not** include the device's flash calibration values.
GUI open/short standards are acquired and applied independently of device
calibration, so results need not equal the device display. Frequency and
range are the settings sent by this app; changing them through the device's menu
or another client during capture would invalidate that session's metadata.
Firmware log timestamps are a dummy counter, so time plots use host monotonic
arrival times. Statistics describe measurement-to-measurement variation, not
individual raw ADC samples.

## Export and verification

Use **Export window CSV** to save the current bounded window, unchanged U/I
vectors, measured and corrected Z, source, Z calibration standards, settings, and derived
parameters. Each plot toolbar can save its figure. Try the
app without a device using simulated noisy measurements of a 1 kΩ + 100 nF series
RC (simulation assumes a 1,600 Ω reference):

```sh
python3 tools/measurement_gui.py --demo --autostart
python3 tools/measurement_gui.py --port /dev/ttyACM0 --range 2 --frequency 100 --window 1000
python3 -m unittest discover -s tools/tests -v
```

Tests cover formulas, phase wrapping, malformed/partial logs, serial sequencing
and shutdown (including real pySerial over a pseudo-terminal), rolling windows,
all rendered views, and a Tk demo/export smoke test. The Tk test is skipped when
no graphical display is accessible. Simulated tests do not verify analog hardware.

The GUI embeds Matplotlib using its [Tk canvas](https://matplotlib.org/stable/gallery/user_interfaces/embedding_in_tk_sgskip.html)
and uses [pySerial's bounded reads/writes](https://pyserial.readthedocs.io/en/latest/pyserial_api.html)
in a background thread so serial waits do not block the interface.

## Excitation amplitude

**Excitation [0–4095 DAC p-p]** sets the generator's peak-to-peak DAC span from **0 to
4,095**. Press **Start** to apply it; Stop/Start starts fresh statistics when
changing amplitude. Both data sources use this setting, and both CSV exports
record `excitation_amplitude_code`. Z calibration profiles are kept separately
for each amplitude. Demo waveforms scale with the selected amplitude.

The console command is:

```text
amplitude 2730
```

The sine is centered at DAC code 2,048. Code **0** produces a constant midscale
DAC output, removing AC excitation while keeping the sampling timing active.
Code **4,095** produces the full 0–4,095 sine span. The existing 1 V output uses
code **2,730**, and the existing 100 mV output uses code **272**. These are DAC
codes, not millivolts; the voltage at the DUT depends on the analog output path.
The separate DC offset setting is unchanged.

Amplitude changes are rejected during firmware calibration. Calibration uses
the existing 1 V preset, then restores the previously selected code. The selected
amplitude is not stored in flash and resets to the 1 V preset at startup.
The GUI stops acquisition if the device does not confirm the requested code;
install firmware with the `amplitude` command before using it.

```sh
python3 tools/measurement_gui.py --port /dev/ttyACM0 --source raw --amplitude 1365
python3 tools/measurement_gui.py --port /dev/ttyACM0 --source raw --mux-off --amplitude 0
```

## PGA/ADC noise capture

In the GUI, select **PGA/ADC noise (MUX off)**, choose the source and range,
then press **Start**. **Raw ADC** shows the noise buffers with DC level and
residual RMS; **meas-log** shows the demodulated noise vector distribution.
Stop acquisition to change the checkbox. Starting with the checkbox cleared
sends `mux on` and restores normal I/U switching. Stop retains the MUX state;
neither mode automatically enables autorange.

Noise sessions keep their own calibration profile, disable Z calibration,
and show impedance and R/C/L/Q/D as N/A. Both CSV exports include `mux_enabled`
so noise captures remain identifiable after export. Demo mode simulates noise
when the checkbox is selected, independently of the chosen demo fixture.

```sh
python3 tools/measurement_gui.py --port /dev/ttyACM0 --source raw --mux-off --range 1
python3 tools/measurement_gui.py --demo --source raw --mux-off --autostart
```

The console command `mux off` opens both analog input switches to the PGA and
keeps them open during normal measurements and `adc-raw` captures. It disables
autorange and holds the current range. Select a manual range to choose the PGA
gain, for example:

```text
mux off
range 1
adc-raw i 1024
adc-raw u 1024
```

At range 1, the I capture uses PGA gain 1,000 and the U capture uses gain 1.
Range 4 uses unity gain for both. The channel labels select the usual gain path;
both physical inputs stay disconnected. Excitation continues as usual, and the
disconnected PGA input can still pick up interference. Impedance values in this
mode do not describe a connected DUT.

The GUI sends the selected MUX state explicitly on each Start and waits for the
measurement task's acknowledgement before acquiring. A missing acknowledgement
(including older firmware without `mux`) stops acquisition with an error.
The range and frequency commands preserve the disconnected state. Calibration and
autorange commands are rejected until `mux on` restores automatic I/U input
selection. Finish or cancel any active device calibration before `mux off`.
Use `range a` afterward if autorange is wanted. The MUX defaults to enabled on
restart; this setting is not stored in flash.

# ADC console capture

Flash firmware with the `adc-raw` command first. Install Python dependencies:

```sh
python3 -m pip install -r tools/requirements.txt
```

Capture 512 samples each from U and I at 115200 baud:

```sh
python3 tools/adc_capture.py --port /dev/ttyACM0 --samples 512 --check
```

This disables `meas-log` output and leaves excitation, ADC rate, and range
unchanged. Close other serial monitors before running it. Each channel is
captured separately; the traces have independent phases and are not simultaneous.
Normal measurement updates pause while each raw buffer is captured and printed.

To explicitly select 1 kHz excitation and unity gain for both channels:

```sh
python3 tools/adc_capture.py --port /dev/ttyACM0 --frequency 1000 --range 4 --check
```

The selected settings remain active afterward. With other gain ranges, the I/U
ratio compares raw ADC codes after different PGA gains; it is not an impedance
or a calibrated physical current/voltage ratio.

Each run writes a new directory under `build/adc-captures/` with:

- `u.csv`, `i.csv`: signed 24-bit ADC codes and sequential sample indices.
- `console.txt`: serial transcript, also retained on failed captures.
- `summary.json`: DC/AC statistics, sine amplitudes, fit quality, clipping checks,
  I/U ratios, thresholds, and requested settings.
- `adc.png`: both signals on the same scale plus separate plots with sine fits.

The default expectation is a U sine with R² at least 0.9 and peak amplitude at
least 1,000 codes, I/U sine-amplitude and AC-RMS ratios no greater than 10%, and
no samples within 0.5% of the ADC rails. These are configurable diagnostic
thresholds, not a hardware specification. `--check` exits with status 2 when they
fail; transport/protocol errors exit with status 1. Preserve at least two sine
cycles in the capture for meaningful analysis.

The tone is estimated from U in cycles/sample and fitted to both channels.
The time axis uses sample index by default because the console does not report
the actual ADC sample rate. Supply `--sample-rate <samples-per-second>` only when
that rate is known. All values remain ADC codes, not volts or amperes.

Use `--show` to open the plot, or replot an existing capture without serial access:

```sh
python3 tools/adc_capture.py --input build/adc-captures/<run> --output build/adc-replot
python3 -m unittest discover -s tools/tests -v
```

`--output` must name a directory that does not already exist, protecting older
captures from being overwritten. This tool does not flash firmware.
