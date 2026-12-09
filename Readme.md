# RLC Tweezers

![alt Tweezers concept 3D model](docs/3D_model.png)

Firmware for a handheld ([schematics](docs/V2.0.PDF)), battery-powered instrument built on an STM32G431
MCU.

## Technical description

It uses well known automatic-bridge approach.

![alt Block diagram](docs/LCR-block-diagram.png)

### Excitation generator

Excitation signal is formed with DAC on the MCU. It allows to have different frequencies, waveforms, amplitudes of the excitation signal.

Three measurement frequencies can be formed by the instrument: 100 Hz, 1 kHz, 10 kHz.

DAC output is filtered by cascaded LPF. One is ~990 Hz cutoff, one is ~9960 Hz. It allows to produce clean sinusoidal waveforms on the output.
Signal switch allows to select which filter should be in use.

After the switch buffer is placed to have a good load immunity and
create a opportunity to have an offset of the output for polarized parts measurements (diodes, electrolytic capacitors).
On the buffer output 1.6 k resistor is placed to limit short circuit current.

Excitation generator works coherently with the ADC, hence the synchronous detection can be applied then.


### U/I measument channels

U channel uses the differential amplifier to measure the exact voltage across the unknown component Zx.

For the I measurements the transimpedance amplifier is used. Reference resistor in it is 1.6k.
It allows to have excitation voltage on output on shorted Zx terminals hence the exciation source has approximately
the same output impedance (1.6 k). Accuracy of the excitation source impedance shouldn't be very high, just to allow
to have approximately the same amplitude (1 V or 0.1 V) on the I amplifier when Zx is very low. It is achieved
by terminating the excitation amp output by 1.6k resistor in series.

### Ranging amplifier

Two stage amplifier with switched gain amplifies weak signals if I or U channel.
Each stage has x1, x10, x100 gains, which allow to have common amplification up to x10000.

Effectively only x1000 amplification is used.

### Measurement process

1. Meter digitises the resulting voltage and current with a 24-bit Σ-Δ ADC.
   It switches between U/I channels and selects proper amplification of the range amplifier.
2. Having the digitized sinusoidal excitation voltage and current one can calculate the imaginary and real parts of each signal
   using the synchronous detection technique (convolute each signal with sine and cosine basis functions and integrate results).
3. Having the complex I/U measurements complex resistance can be calculated.
4. From Z one can easily derive the series/parallel equivalent R, L, C and
   the dissipation / quality factors. These are calculated by the instrument, and then
   parameters are displayed on an OLED. 

### Calibration

In order to have a zero phase offset in U/I channels, device should be calibrated.

Short and open calibration can be performed.

## Algorithms and underlying math

### Excitation: DAC + DMA sine

`wave_generator.c` precomputes a **128-point sine table** at startup
using a quarter-LUT (`sine_quarter[]` ∈ [0, 1]) and the helper
`get_sine_point_from_quarter_lut()`, mapping each index to the right
quadrant so only a 33-entry table is stored. The table is copied to:

    dac_wavegen_array[i] = DAC_MAX/2 + AMPL · sin(2π · i / 128)

`DAC1` channel 2 streams this buffer via DMA on each trigger of a
timer. The output frequency is set purely by the timer rate:

| Excitation | Timer rate     | Comment                  |
|-----------:|----------------|--------------------------|
|   100 Hz   |  12 800 Hz     | LP filter switched in    |
|    1 kHz   |   128 000 Hz   | -                        |
|   10 kHz   | 1 280 000 Hz   | -                        |

A second DAC channel produces a programmable DC offset for biasing
electrolytic/polarised parts.

### Acquisition: ADS127L11 + DMA

`measurement_adc.c` configures the ADS127L11 (24-bit Σ-Δ) for an
**OSR** appropriate to the chosen excitation, so that exactly
**8 ADC samples cover one excitation period**. The ADC's DRDY pin
fires an EXTI; the ISR kicks off a 3-byte SPI/DMA read that lands a
sign-extended 24-bit sample into `sample_u.sample`. The first sample
after each request is discarded to allow the filter pipeline to flush.

### Synchronous / lock-in detection

Within the DRDY ISR (`adc_data_ready_handler()` in `measurement_adc.c`)
each new sample x[n] is mixed with an 8-point **sin/cos LUT** of
amplitude 63 (`sin5_lut[]`, `cos5_lut[]`), and the product is scaled
back by `>> 6`, so each term is ≈ x[n] · sin/cos (gain 63/64):

    I_integrator += (x[n] · sin_lut[n mod 8]) >> 6
    Q_integrator += (x[n] · cos_lut[n mod 8]) >> 6

The integrators are `int64_t`. A single product fits in 32 bits
(2²³ · 63 < 2³¹), but the sum over a 10 kHz measurement
(25 600 samples) would overflow a 32-bit accumulator at full scale.

The number of samples N per capture depends on the excitation
frequency (`samples_per_meas_lut[]` in `measurement_thread.c`) and is
always a multiple of 8, i.e. a whole number of periods:

| Excitation | ADC rate | N      | Periods integrated |
|-----------:|---------:|-------:|-------------------:|
|   100 Hz   |   800 Hz |    320 |                 40 |
|    1 kHz   |   8 kHz  |  3 200 |                400 |
|   10 kHz   |  80 kHz  | 25 600 |              3 200 |

After the capture completes, the measurement task reads the
integrators with `adc_get_iq()` and forms the complex baseband:

    Ṽ = (I_integrator + j · Q_integrator) / N

For a sine of amplitude A in phase with the reference, |Ṽ| ≈ A/2.
This is the classic lock-in / quadrature DFT-at-one-bin estimator: by
correlating against the known excitation reference, noise at every
other frequency is rejected — bandwidth scales as 1/N.

The same routine is run twice per measurement cycle: once with the
PGA muxed to the **I** node, then muxed to the **U** node, yielding
Ĩ and Ũ. Each vector is then phase-corrected and multiplied by the
range factor (`Ki`, `Ku`) of the current range. No smoothing filter
is applied between measurement cycles: every result comes from a
single pair of captures.

### Raw impedance

`impedance_calc_Z()` forms the measured impedance:

    Zₘ = R_r · (Ũ / Ĩ)

with R<sub>r</sub> = 1600 Ω. Complex division is provided by
`<complex.h>`.

### Open / short calibration

A two-term Möbius-style correction is applied (`impedance_calc_params`):

    Zₓ = (Zₘ − Z_short) / ( 1 − (Zₘ − Z_short)/Z_open )

This is the standard fixture-compensation formula for a series-parasitic
plus shunt-parasitic model: `Z_short` cancels the residual series
impedance of the tweezers/leads, and `Z_open` cancels the parallel
stray admittance across the fixture. `Z_open` and `Z_short` are
captured per excitation frequency by the operator from the menu
("Cal Open" / "Cal Closed").

### Equivalent circuit parameters

With Zₓ = R + jX and ω = 2πf, the firmware reports both the
**series** and the **parallel** equivalents, plus dissipation and
quality factors:

| Quantity                             | Formula                    |
|--------------------------------------|----------------------------|
| Series resistance R<sub>s</sub>      | R                          |
| Series inductance L<sub>s</sub>      | X / ω                      |
| Series capacitance C<sub>s</sub>     | −1 / (ωX)                  |
| Dissipation factor D                 | −R / X                     |
| Quality factor Q                     | X / R = 1/D                |
| Parallel resistance R<sub>p</sub>    | R<sub>s</sub> · (1 + 1/D²) |
| Parallel inductance L<sub>p</sub>    | L<sub>s</sub> · (1 + D²)   |
| Parallel capacitance C<sub>p</sub>   | C<sub>s</sub> / (1 + D²)   |

Whether the user reads the C or the L row depends on the sign of X
(capacitive vs. inductive); the display thread picks the appropriate
formula based on the selected scheme (series/parallel · C/L).

### Auto-ranging

After each measurement the peaks |Ũ| and |Ĩ| are compared against a
saturation reference `UI_MAX = 4·10⁶` and against a tenth of it. If
either signal saturates the corresponding range is moved one step
down (more attenuation / less gain); if both fall below the
low-threshold, the range is moved up. The bands are interleaved on
the same `ranges[]` table so that exactly one PGA gain change
happens per step. Manual ranges 1…7 disable auto-ranging.

