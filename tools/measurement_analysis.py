"""Console vector parsing, circular statistics, and equivalent-circuit analysis."""

from collections import deque
from dataclasses import dataclass
import math
import re
from typing import Optional

import numpy as np


FIELDS = ("Re I", "Im I", "Re U", "Im U")
FIELD_PATTERN = re.compile(r"(Re I|Im I|Re U|Im U):\s*([^\s,]+)")
NAN_COMPLEX = complex(float("nan"), float("nan"))
PARAMETER_UNITS = {"R": "Ω", "X": "Ω", "C": "F", "L": "H", "Q": "", "D": ""}
RANGE_LABELS = (
    "1 — I ×1000, U ×1", "2 — I ×100, U ×1", "3 — I ×10, U ×1",
    "4 — I ×1, U ×1", "5 — I ×1, U ×10", "6 — I ×1, U ×100",
    "7 — I ×1, U ×1000",
)
RANGE_GAINS = ((1000, 1), (100, 1), (10, 1), (1, 1), (1, 10), (1, 100), (1, 1000))
Z_CALIBRATION_COUNT = 5
Z_CALIBRATION_MIN_PEAK = 1000.0
Z_CALIBRATION_MAX_WEAK_RATIO = 0.05
Z_CALIBRATION_MAX_SPREAD = 0.25
Z_CALIBRATION_POLE_LIMIT = 1e-12


@dataclass
class ImpedanceCalibration:
    """Measured standards for Zcorrected = (Zm - Zshort)/(1 - Zm/Zopen)."""

    z_short: Optional[complex] = None
    y_open: Optional[complex] = None

    @property
    def z_open(self):
        if self.y_open is None:
            return None
        return 1 / self.y_open if self.y_open != 0 else complex(math.inf, 0)

    def reset(self):
        self.z_short = None
        self.y_open = None

    def metadata(self):
        """Finite admittance represents an ideal open without infinity in CSV."""
        return (self.z_short.real if self.z_short is not None else "",
                self.z_short.imag if self.z_short is not None else "",
                self.y_open.real if self.y_open is not None else "",
                self.y_open.imag if self.y_open is not None else "")

    def calibrate(self, fixture, measurements, gain_range, reference):
        if fixture not in ("Short", "Open"):
            raise ValueError("Select Short or Open impedance calibration")
        if gain_range not in range(1, 8) or not math.isfinite(reference) or reference <= 0:
            raise ValueError("Calibration needs a valid range and positive reference resistance")
        samples = list(measurements)[-Z_CALIBRATION_COUNT:]
        if len(samples) < Z_CALIBRATION_COUNT:
            raise ValueError(f"Capture at least {Z_CALIBRATION_COUNT} fresh measurements first")
        current = np.array([sample.current for sample in samples])
        voltage = np.array([sample.voltage for sample in samples])
        if not np.all(np.isfinite(current)) or not np.all(np.isfinite(voltage)):
            raise ValueError("Calibration needs unclipped, valid I and U captures; adjust range and retry")
        strong, weak = (current, voltage) if fixture == "Short" else (voltage, current)
        gain = RANGE_GAINS[gain_range - 1][0 if fixture == "Short" else 1]
        if np.any(np.abs(strong) * 2 * gain < Z_CALIBRATION_MIN_PEAK):
            raise ValueError("Reference channel is too small for Z calibration; check the connection/range")
        if float(np.mean(np.abs(weak))) > Z_CALIBRATION_MAX_WEAK_RATIO * float(np.mean(np.abs(strong))):
            raise ValueError(f"Connect the {fixture.lower()} standard: the other channel must be negligible")

        # Average uncorrected Z for short and uncorrected Y for open. Averaging
        # admittance keeps an ideal open (I == 0) valid and reduces reciprocal bias.
        values = reference * voltage / current if fixture == "Short" else current / (reference * voltage)
        mean = complex(np.mean(values))
        scale = reference if fixture == "Short" else 1 / reference
        if (not np.all(np.isfinite(values)) or
                float(np.std(values)) > max(Z_CALIBRATION_MAX_SPREAD * abs(mean), 1e-4 * scale)):
            raise ValueError("Standard impedance is unstable; wait for settling and collect fresh captures")

        z_short = mean if fixture == "Short" else self.z_short
        y_open = mean if fixture == "Open" else self.y_open
        if z_short is not None and y_open is not None and abs(1 - z_short * y_open) <= 1e-6:
            raise ValueError("Open and short standards are indistinguishable")
        if fixture == "Short":
            self.z_short = mean
        else:
            self.y_open = mean
        return self.z_short if fixture == "Short" else self.z_open

    def correct(self, measured):
        measured = np.asarray(measured, dtype=complex)
        short = self.z_short if self.z_short is not None else 0j
        admittance = self.y_open if self.y_open is not None else 0j
        result = np.full(measured.shape, NAN_COMPLEX, dtype=complex)
        with np.errstate(divide="ignore", invalid="ignore", over="ignore"):
            denominator = 1 - measured * admittance
            valid = np.isfinite(measured) & np.isfinite(denominator) & (np.abs(denominator) > Z_CALIBRATION_POLE_LIMIT)
            np.divide(measured - short, denominator, out=result, where=valid)
        return np.where(np.isfinite(result), result, NAN_COMPLEX)


@dataclass(frozen=True)
class Measurement:
    elapsed: float
    current: complex
    voltage: complex


def parse_measurement(line, elapsed):
    """Ignore console chatter; reject incomplete, duplicate, or nonfinite vectors.

    Firmware log timestamps are a dummy counter, so elapsed is host monotonic time.
    """
    if "Im I:" not in line and "Re I:" not in line:
        return None
    fields = FIELD_PATTERN.findall(line)
    if len(fields) != 4 or set(name for name, _ in fields) != set(FIELDS):
        raise ValueError("Incomplete or duplicate U/I vector fields")
    try:
        values = {name: float(value) for name, value in fields}
    except ValueError as error:
        raise ValueError("Invalid U/I numeric field") from error
    if not all(math.isfinite(value) for value in values.values()):
        raise ValueError("Nonfinite U/I vector")
    return Measurement(elapsed, complex(values["Re I"], values["Im I"]),
                       complex(values["Re U"], values["Im U"]))


def circular_statistics(angles):
    """Circular mean/std and signed residuals in degrees, ignoring missing phases."""
    angles = np.asarray(angles, dtype=float)
    valid = np.isfinite(angles)
    residuals = np.full(angles.shape, np.nan)
    if not np.any(valid):
        return math.nan, math.nan, residuals
    resultant = np.mean(np.exp(1j * angles[valid]))
    length = min(1.0, float(abs(resultant)))
    if length < 1e-12:
        return math.nan, math.nan, residuals
    mean = float(np.angle(resultant))
    residuals[valid] = np.degrees(np.angle(np.exp(1j * (angles[valid] - mean))))
    jitter = math.degrees(math.sqrt(max(0.0, -2 * math.log(length))))
    return math.degrees(mean), jitter, residuals


def vector_statistics(values):
    values = np.asarray(values, dtype=complex)
    values = values[np.isfinite(values)]
    if not len(values):
        return dict(count=0, mean=NAN_COMPLEX, std_re=math.nan, std_im=math.nan,
                    magnitude_mean=math.nan, magnitude_std=math.nan,
                    phase_mean=math.nan, jitter=math.nan, residuals=np.array([]))
    angles = np.where(np.abs(values) > 0, np.angle(values), np.nan)
    phase_mean, jitter, residuals = circular_statistics(angles)
    ddof = 1 if len(values) > 1 else 0
    return dict(count=len(values), mean=complex(np.mean(values)),
                std_re=float(np.std(values.real, ddof=ddof)),
                std_im=float(np.std(values.imag, ddof=ddof)),
                magnitude_mean=float(np.mean(np.abs(values))),
                magnitude_std=float(np.std(np.abs(values), ddof=ddof)),
                phase_mean=phase_mean, jitter=jitter, residuals=residuals)


def impedance_from_vectors(voltage, current, reference):
    """Vectors already include PGA scale and per-channel phase correction."""
    voltage, current = np.broadcast_arrays(np.asarray(voltage, dtype=complex),
                                          np.asarray(current, dtype=complex))
    result = np.full(voltage.shape, NAN_COMPLEX, dtype=complex)
    with np.errstate(divide="ignore", invalid="ignore", over="ignore"):
        np.divide(voltage, current, out=result, where=np.abs(current) > 0)
        result *= reference
    return np.where(np.isfinite(result), result, NAN_COMPLEX)


def circuit_parameters(impedance, frequency, model="Series"):
    """Positive C/L for the matching reactance sign, passive Q/D magnitudes.

    Values that do not exist for a particular equivalent circuit are NaN. Q and
    D are undefined for negative resistance and a zero impedance. Ideal limits
    (e.g. Q=inf for a pure reactance) are retained numerically.
    """
    if not math.isfinite(frequency) or frequency <= 0:
        raise ValueError("Frequency must be finite and positive")
    if model not in ("Series", "Parallel"):
        raise ValueError("Model must be Series or Parallel")
    z = np.asarray(impedance, dtype=complex)
    valid = np.isfinite(z)
    r, x = z.real, z.imag
    omega = 2 * math.pi * frequency
    nan = np.full(z.shape, np.nan)
    with np.errstate(divide="ignore", invalid="ignore", over="ignore"):
        q = np.divide(np.abs(x), r, out=nan.copy(), where=valid & (r >= 0))
        d = np.divide(r, np.abs(x), out=nan.copy(), where=valid & (r >= 0))
        if model == "Series":
            resistance = np.where(valid, r, np.nan)
            capacitance = np.divide(-1.0, omega * x, out=nan.copy(), where=valid & (x < 0))
            inductance = np.where(valid & (x > 0), x / omega, np.nan)
        else:
            y = np.divide(1.0, z, out=np.full(z.shape, NAN_COMPLEX), where=valid & (np.abs(z) > 0))
            resistance = np.divide(1.0, y.real, out=nan.copy(), where=np.isfinite(y))
            capacitance = np.where(np.isfinite(y) & (y.imag > 0), y.imag / omega, np.nan)
            inductance = np.divide(-1.0, omega * y.imag, out=nan.copy(),
                                   where=np.isfinite(y) & (y.imag < 0))
    return {"R": resistance, "X": np.where(valid, x, np.nan), "C": capacitance,
            "L": inductance, "Q": q, "D": d}


class MeasurementHistory:
    """Bounded session history; changing range/frequency starts a fresh session."""

    def __init__(self, window=500, frequency=1000, reference=1600.0, *, mux_enabled=True):
        if not 2 <= window <= 10000:
            raise ValueError("Window must be between 2 and 10000 measurements")
        if frequency not in (100, 1000, 10000):
            raise ValueError("Select 100, 1000, or 10000 Hz")
        if not math.isfinite(reference) or reference <= 0:
            raise ValueError("Reference resistance must be finite and positive")
        self.samples = deque(maxlen=window)
        self.frequency = frequency
        self.reference = reference
        self.mux_enabled = mux_enabled
        self.total = 0
        self.calibration = ImpedanceCalibration()

    def append(self, measurement):
        self.samples.append(measurement)
        self.total += 1

    def snapshot(self, model="Series"):
        current = np.array([sample.current for sample in self.samples], dtype=complex)
        voltage = np.array([sample.voltage for sample in self.samples], dtype=complex)
        measured = (impedance_from_vectors(voltage, current, self.reference) if self.mux_enabled else
                    np.full(current.shape, NAN_COMPLEX, dtype=complex))
        z = self.calibration.correct(measured)
        phase_difference = np.where((np.abs(current) > 0) & (np.abs(voltage) > 0),
                                    np.angle(voltage) - np.angle(current), np.nan)
        mean, jitter, residuals = circular_statistics(phase_difference)
        return dict(time=np.array([sample.elapsed for sample in self.samples]), frequency=self.frequency,
                    current=current, voltage=voltage, measured_impedance=measured, impedance=z,
                    statistics={"I": vector_statistics(current), "U": vector_statistics(voltage),
                                "Z": vector_statistics(z)},
                    phase_difference=dict(phase_mean=mean, jitter=jitter, residuals=residuals),
                    parameters=circuit_parameters(z, self.frequency, model))


def format_number(value, unit="", precision=5):
    if np.isnan(value):
        return "N/A"
    if np.isinf(value):
        return ("−∞" if value < 0 else "∞") + (f" {unit}" if unit else "")
    if unit and unit != "°" and value != 0:
        prefixes = {-12: "p", -9: "n", -6: "µ", -3: "m", 0: "", 3: "k", 6: "M", 9: "G", 12: "T"}
        exponent = max(-12, min(12, 3 * math.floor(math.log10(abs(value)) / 3)))
        return f"{value / 10 ** exponent:.{precision}g} {prefixes[exponent]}{unit}"
    return f"{value:.{precision}g}" + (f" {unit}" if unit else "")
