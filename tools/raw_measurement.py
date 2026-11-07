"""Reconstruct fundamental I/Q vectors from the firmware's raw ADC buffers."""

from dataclasses import dataclass

import numpy as np

from measurement_analysis import Measurement, NAN_COMPLEX, RANGE_GAINS


SAMPLES_PER_PERIOD = 8
RAW_SOURCE = "Raw ADC"
LOG_SOURCE = "meas-log"


@dataclass(frozen=True)
class RawChannel:
    samples: np.ndarray
    fitted: np.ndarray
    vector: complex
    dc: float
    amplitude: float
    residual_rms: float
    r_squared: float
    near_rail: int


def fit_raw_channel(samples):
    samples = np.asarray(samples)
    if (samples.ndim != 1 or not 32 <= len(samples) <= 1024 or
            len(samples) % SAMPLES_PER_PERIOD != 0 or not np.all(np.isfinite(samples))):
        raise ValueError("Raw capture needs 32..1024 samples in whole eight-sample periods")
    if np.any(samples < -(1 << 23)) or np.any(samples > (1 << 23) - 1):
        raise ValueError("Raw sample is outside signed 24-bit ADC range")
    values = samples.astype(float)
    phase = 2 * np.pi * np.arange(len(values)) / SAMPLES_PER_PERIOD
    design = np.column_stack((np.sin(phase), np.cos(phase), np.ones(len(values))))
    coefficients = np.linalg.lstsq(design, values, rcond=None)[0]
    fitted = design @ coefficients
    residual = values - fitted
    energy = float(np.sum((values - np.mean(values)) ** 2))
    r_squared = max(0.0, 1 - float(residual @ residual) / energy) if energy > 0 else 0.0
    # Firmware convention: mean ADC × sine + j mean ADC × cosine (half peak).
    vector = complex(coefficients[0], coefficients[1]) / 2
    if energy == 0:
        vector = 0j
        coefficients[:] = (0, 0, values[0])
        fitted = np.full(len(values), values[0])
        residual = values - fitted
    return RawChannel(samples.astype(np.int32, copy=True), fitted, vector,
                      float(coefficients[2]), float(np.hypot(*coefficients[:2])),
                      float(np.sqrt(np.mean(residual ** 2))), r_squared,
                      int(np.count_nonzero(np.abs(values) >= ((1 << 23) - 1) * 0.995)))


@dataclass(frozen=True)
class RawCapture:
    elapsed: float
    current: RawChannel
    voltage: RawChannel

    def measurement(self, gain_range):
        """Near-rail buffers remain visible, but cannot produce trusted impedance."""
        gain_i, gain_u = RANGE_GAINS[gain_range - 1]
        current = self.current.vector / gain_i if self.current.near_rail == 0 else NAN_COMPLEX
        voltage = self.voltage.vector / gain_u if self.voltage.near_rail == 0 else NAN_COMPLEX
        return Measurement(self.elapsed, current, voltage)


def analyze_raw_capture(elapsed, current, voltage):
    if len(current) != len(voltage):
        raise ValueError("I/U captures must contain the same number of points")
    return RawCapture(elapsed, fit_raw_channel(current), fit_raw_channel(voltage))
