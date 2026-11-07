# Timer architecture (`src/drivers/tim.c`)

All four timers run from the STM32G4's timer-kernel clock (102.4 MHz with the
current PLL configuration in `system_clock.c`). The chain is **fully cascaded
in hardware** via internal trigger inputs (ITRx) and TRGO outputs — once
`TIM_timing_gen_init()` runs, the CPU does not need to feed any of the timers
in the steady state. The cascade has two outputs that leave the MCU: TIM1_CH1
on PA8 (ADC SCLK) and TIM3_CH4 on PB1 ("analog ready" gate).

## Role of each timer

| Timer | Mode | Clock source | Divider | Output | Job |
|-------|------|--------------|---------|--------|-----|
| **TIM1** | PWM CH1 (PA8) | internal kernel clock | PSC=0, ARR=4 (×5), Pulse=2 | PA8 (AF6) | Generates the **20.48 MHz SCLK** for the external ADS127L11 Σ-Δ converter. Started once, never stopped. |
| **TIM2** | base + TRGO_UPDATE | internal kernel clock | PSC=1 (÷2), ARR=`periods[freq]` | TRGO (internal) + DAC DMA req | Sets the **DAC sample rate** = 128 × f<sub>excitation</sub>. Each TRGO clocks one DAC LUT step *and* one TIM4 tick. Started in init; stopped only by `TIM_sampling_stop()` during a frequency change. |
| **TIM4** | base + TRGO_UPDATE | **ITR1 (= TIM2 TRGO)** | PSC=0, ARR=127 (÷128) | TRGO (internal) | Divides TIM2's stream by 128, producing one tick per **full DAC sine period**. Its TRGO is the "start of new sine cycle" event. Started in init, never stopped. |
| **TIM3** | one-pulse-mode + PWM CH4 (PB1) | **ITR3 (= TIM4 TRGO)** | PSC=0, ARR=65535, CCR4=1 | PB1 (AF2) | Acts as the **"wait one full sine period after start, then assert PB1"** delay. Re-armed per measurement by `TIM_timing_gen_start/stop()`. OPM bit set so it self-disables after the pulse. |

## Frequency math

With kernel clock = HCLK = 102.4 MHz and TIM2 internal divider /2, TIM2 counts
at 51.2 MHz. The `periods[]` table picks the ARR so TIM2 TRGO = 128·f:

| `freq` code   | `periods[freq]` | TIM2 TRGO                  | DAC sample rate | Sine excitation | TIM4 tick |
|---------------|----------------:|----------------------------|-----------------|-----------------|-----------|
| FREQ_12800Hz  | 3999            | 51.2 MHz / 4000 = 12.8 kHz | 12.8 kHz        | **100 Hz**      | 100 Hz    |
| FREQ_128kHz   |  399            | 51.2 MHz /  400 = 128 kHz  | 128 kHz         | **1 kHz**       |  1 kHz    |
| FREQ_1280kHz  |   39            | 51.2 MHz /   40 = 1.28 MHz | 1.28 MHz        | **10 kHz**      | 10 kHz    |

TIM1 PWM (PA8) is independent of `freq`: 102.4 MHz / (4+1) = **20.48 MHz**,
fixed.

## Re-arm semantics

The two stop/start primitives touch different timers:

```
TIM_sampling_stop()             → clears TIM2 CR1.CEN
                                  (kills DAC + TIM4 + TIM3 chain)
TIM_timing_gen_set_frequency()  → reloads TIM2 ARR, forces UG on TIM2/TIM3,
                                  resets TIM4 CNT, re-enables TIM2 and TIM3
TIM_timing_gen_start()          → EGR.UG on TIM3, sets TIM3 CR1.CEN
TIM_timing_gen_stop()           → clears TIM3 CR1.CEN, EGR.UG on TIM3
```

So during normal acquisition only TIM3 is being toggled — TIM2 and TIM4 stay
live and the DAC LUT pointer marches on continuously across a
`wave_generator_stop()` / `wave_generator_start()` boundary. (That matters for
U/I phase coherence: TIM2 *does* keep the DAC phase deterministic between
channels; the missing piece is that PB1 isn't routed back into the
demodulator's `phase_cnt = 0` reset in `measurement_adc.c`.)

## The TIM3 pulse on PB1

With OCMODE = PWM1, OCPolarity = LOW, CCR4 = 1, ARR = 65535, OPM = 1, clock
source = TIM4 TRGO:

```
TIM3 CNT  : 0     1                                 65535
PB1 state : LOW   HIGH  HIGH  HIGH  ...  ...  ...   HIGH
            └──┘
            1 TIM4 tick = exactly 1 full sine period of the excitation
```

PB1 is held **LOW for one full excitation period** after
`TIM_timing_gen_start()`, then goes HIGH and latches there until the next
re-arm (OPM stops the counter at ARR). The intent — per the file comment — is
to wait one full sine period for the analog front-end to stabilise after the
DAC starts swinging, *then* release the ADC start gate. This signal is wired
out on PB1, but the ADS127L11 driver never asserts/reads it from software
(`measurement_adc.c:35`, `start_conv_pin_control = NULL`), so whether the
hardware actually uses this gate depends on the schematic.

## Interconnection diagram

```
            HCLK = 102.4 MHz  (PLL_R, set in system_clock.c)
                 │
                 │  (timer kernel clock, both APB buses /1)
   ┌─────────────┼──────────────┬──────────────┬──────────────┐
   │             │              │              │              │
   ▼             ▼              ▼              ▼              ▼
┌──────┐     ┌──────┐       ┌──────┐       ┌──────┐         (CPU /
│ TIM1 │     │ TIM2 │       │ TIM4 │       │ TIM3 │          AHB)
│ PSC=0│     │ PSC=1│       │ PSC=0│       │ PSC=0│
│ ARR=4│     │ ARR= │       │ARR=  │       │ARR=  │
│CCR=2 │     │ 3999 │       │ 127  │       │65535 │
│PWM1  │     │ 399  │       │      │       │CCR=1 │
│ CH1  │     │ 39   │       │      │       │OPM   │
└──┬───┘     └──┬───┘       │      │       │PWM1  │
   │            │           │      │       │ CH4  │
   │ PWM        │ TRGO      └───┬──┘       └──┬───┘
   │ output     │ UPDATE        │             │
   │            │               │ TRGO        │ PWM
   ▼            │               │ UPDATE      │ output
  PA8           │               │             │
 (AF6)          │               │             ▼
20.48 MHz       │   ┌───────────┘            PB1
SCLK to    ┌────┼───┘  │                   (AF2)
ADS127L11  │    │      │                  "ADC start /
  │        │    │      │ ITR1              analog ready" gate
  │        │    │      │ (TIM2 TRGO)       (LOW for 1 sine period
  │        │    │      ▼                    after re-arm, then HIGH;
  │        │    │   TIM4 clock              hardware-only path —
  │        │    │   (counts 128 DAC         not asserted by SW)
  │        │    │    samples per tick)
  │        │    │      │
  │        │    │      └─ TIM4 TRGO ──── ITR3 ──► TIM3 clock
  │        │    │                                   (1 tick per
  │        │    │                                    full sine period)
  │        │    │
  │        │    ▼
  │        │   DAC1 ch2 DMA request
  │        │   (advances 128-point sine
  │        │    LUT by one entry per TRGO)
  │        │    │
  │        │    ▼
  │        │   DAC1_OUT2 ──► analog front-end ──► DUT
  │        │
  │        ▼
  │     (no MCU pin — TIM2 TRGO is internal)
  │
  ▼
 ADS127L11 ── DRDY ──► EXTI11 ──► adc_data_ready_handler()
                                  (SPI2 DMA reads 3-byte sample;
                                   IQ accumulator mixes with
                                   8-point sin/cos LUT)
```

## Observations

1. **The cascade is hardware-only** between TIM2 → TIM4 → TIM3. No ISR, no
   DMA, no CPU — once configured, jitter is just the kernel-clock jitter.

2. **The DAC and the IQ-LUT live in two different clock domains as far as
   software is concerned.** The DAC LUT pointer is advanced by TIM2 TRGO in
   hardware; the IQ-LUT index `phase_cnt` is advanced by the DRDY EXTI ISR in
   `measurement_adc.c`. The only physical link between them is the analog
   signal path through the DUT plus the ADS127L11's internal decimator.
   Synchronising the two would normally be the job of PB1, but that loop is
   open in software.

3. **TIM3's `ARR = 65535` is wasted resolution.** With CCR4 = 1 and OPM, only
   the first tick matters; the counter then idles all the way to 65535 before
   disarming. Could be ARR = 1 (or any value ≥ CCR) — purely cosmetic, but
   it would make the intent clearer.

4. **`TIM_sampling_stop()` is asymmetric.** It stops TIM2 only; TIM3 is *not*
   re-armed after `TIM_timing_gen_set_frequency()` calls it. Currently fine
   because `set_frequency()` does its own re-enable, but the asymmetry is a
   footgun if anyone calls `TIM_sampling_stop()` outside that flow.

5. **The pulse-duration on PB1 scales with excitation period** (10 ms at
   100 Hz, 100 µs at 10 kHz). At 10 kHz, "wait one full sine period before
   sampling" is only 100 µs — likely shorter than the analog low-pass step
   response at the 100 Hz band (where `GPIO_set_filter_low_freq(1)` swaps in
   a lower-cutoff filter). The hardware delay is not quite frequency-aware.
