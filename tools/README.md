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
