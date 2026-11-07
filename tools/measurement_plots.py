"""Matplotlib views shared by the GUI and headless rendering tests."""

import numpy as np
from matplotlib.figure import Figure
from matplotlib.ticker import EngFormatter, ScalarFormatter

from measurement_analysis import PARAMETER_UNITS, format_number


COLORS = {"I": "#d97706", "U": "#0284c7", "Z": "#7c3aed"}


class MeasurementPlots:
    def __init__(self):
        self.figures = {
            "Vectors": Figure(figsize=(12, 5), layout="constrained"),
            "Distributions": Figure(figsize=(12, 7), layout="constrained"),
            "Parameters": Figure(figsize=(12, 7), layout="constrained"),
            "Raw ADC": Figure(figsize=(12, 6), layout="constrained"),
        }
        self.axes = {
            "Vectors": self.figures["Vectors"].subplots(1, 3),
            "Distributions": self.figures["Distributions"].subplots(2, 3),
            "Parameters": self.figures["Parameters"].subplots(2, 3),
            "Raw ADC": self.figures["Raw ADC"].subplots(2, 1),
        }

    @staticmethod
    def _base(axis, title, xlabel, ylabel):
        axis.clear()
        axis.set(title=title, xlabel=xlabel, ylabel=ylabel)
        axis.grid(True, alpha=0.2)
        axis.tick_params(labelsize=8)

    @staticmethod
    def _empty(axis, text="Waiting for measurements"):
        axis.text(0.5, 0.5, text, ha="center", va="center", transform=axis.transAxes,
                  color="#64748b")

    def render(self, name, snapshot, model="Series"):
        if name == "Vectors":
            self._vectors(snapshot)
        elif name == "Distributions":
            self._distributions(snapshot)
        elif name == "Parameters":
            self._parameters(snapshot, model)
        elif name == "Raw ADC":
            self._raw(snapshot)

    def _raw(self, snapshot):
        capture = snapshot.get("raw_capture")
        for axis, key, field in zip(self.axes["Raw ADC"], ("I", "U"), ("current", "voltage")):
            self._base(axis, f"{key} — raw ADC buffer", "Time from this channel's capture start [ms]", "ADC codes")
            if capture is None:
                self._empty(axis, "Select Raw ADC source and press Start")
                continue
            channel = getattr(capture, field)
            time_ms = np.arange(len(channel.samples)) * 1000 / (8 * snapshot["frequency"])
            axis.plot(time_ms, channel.samples, ".-", color=COLORS[key], markersize=2,
                      linewidth=0.7, label="Raw points")
            axis.plot(time_ms, channel.fitted, "--", color="#334155", linewidth=0.8, label="Sine + DC fit")
            axis.set_title(f"{key}: DC={channel.dc:.1f}, peak={channel.amplitude:.1f}, "
                           f"residual RMS={channel.residual_rms:.1f}, R²={channel.r_squared:.5f}, "
                           f"near-rail points={channel.near_rail}", fontsize=9)
            axis.yaxis.set_major_formatter(EngFormatter())
            axis.legend(fontsize=8, loc="upper right")

    def _vectors(self, snapshot):
        for axis, key, field in zip(self.axes["Vectors"], ("I", "U", "Z"),
                                    ("current", "voltage", "impedance")):
            unit = "Ω" if key == "Z" else "equivalent ADC codes"
            self._base(axis, f"{key} — complex plane", f"Re [{unit}]", f"Im [{unit}]")
            values = snapshot[field]
            valid = values[np.isfinite(values)]
            axis.axhline(0, color="#94a3b8", linewidth=0.7)
            axis.axvline(0, color="#94a3b8", linewidth=0.7)
            axis.set_aspect("equal", adjustable="datalim")
            axis.xaxis.set_major_formatter(EngFormatter())
            axis.yaxis.set_major_formatter(EngFormatter())
            if not len(valid):
                message = "Impedance undefined / calibration pole" if key == "Z" else "No valid channel vectors"
                self._empty(axis, message if len(values) else "Waiting for measurements")
                continue
            axis.scatter(valid.real, valid.imag, s=12, alpha=0.35, color=COLORS[key], label="Window")
            mean = snapshot["statistics"][key]["mean"]
            axis.plot(mean.real, mean.imag, marker="x", color="#dc2626", markersize=8, label="Mean")
            # Do not reuse an older valid Z when the most recent current is zero.
            if np.isfinite(values[-1]):
                latest = values[-1]
                axis.annotate("", xy=(latest.real, latest.imag), xytext=(0, 0),
                              arrowprops=dict(arrowstyle="->", color=COLORS[key], lw=1.8))
                axis.plot(latest.real, latest.imag, "o", color=COLORS[key], markersize=5, label="Latest")
            else:
                axis.text(0.03, 0.97, "Latest undefined", transform=axis.transAxes, va="top")
            axis.update_datalim([[0, 0]])
            axis.autoscale_view()
            axis.margins(0.12)
            axis.legend(fontsize=8, loc="best")

    def _histogram(self, axis, values, color, label, normal=False):
        values = np.asarray(values)
        values = values[np.isfinite(values)]
        if not len(values):
            self._empty(axis, "Phase undefined" if "phase" in axis.get_title().lower() else "No valid data")
            return
        bins = max(5, min(40, int(np.sqrt(len(values)))))
        _, edges, _ = axis.hist(values, bins=bins, color=color, alpha=0.55, label=label)
        mean = float(np.mean(values))
        axis.axvline(mean, color=color, linewidth=1.3)
        std = float(np.std(values, ddof=1)) if len(values) > 1 else 0
        if normal and std > 0:
            x = np.linspace(edges[0], edges[-1], 160)
            density = np.exp(-0.5 * ((x - mean) / std) ** 2) / (std * np.sqrt(2 * np.pi))
            axis.plot(x, density * len(values) * (edges[1] - edges[0]), color="#334155",
                      linewidth=1, label="Normal reference")
        axis.legend(fontsize=7)

    def _distributions(self, snapshot):
        for row, key, field in zip(self.axes["Distributions"], ("I", "U"), ("current", "voltage")):
            values = snapshot[field]
            for axis, part in zip(row[:2], ("Re", "Im")):
                self._base(axis, f"{key}: {part} distribution", f"{part} [equivalent ADC codes]", "Count")
                self._histogram(axis, values.real if part == "Re" else values.imag,
                                COLORS[key], key, normal=True)
                axis.xaxis.set_major_formatter(EngFormatter())
            stats = snapshot["statistics"][key]
            self._base(row[2], f"{key} phase jitter σ = {format_number(stats['jitter'], '°')}",
                       "Wrapped deviation from circular mean [°]", "Count")
            self._histogram(row[2], stats["residuals"], COLORS[key], key)
        relative = snapshot["phase_difference"]
        finite = relative["residuals"][np.isfinite(relative["residuals"])]
        if len(finite):
            self.axes["Distributions"][1, 2].hist(finite, bins=max(5, min(40, int(np.sqrt(len(finite))))),
                                                  histtype="step", color="#7c3aed", label="U − I")
            self.axes["Distributions"][1, 2].legend(fontsize=7)

    def _parameters(self, snapshot, model):
        for axis, (name, values) in zip(self.axes["Parameters"].flat, snapshot["parameters"].items()):
            unit = PARAMETER_UNITS[name]
            latest = format_number(values[-1], unit) if len(values) else "N/A"
            suffix = f" ({model.lower()})" if name in ("R", "C", "L") else ""
            self._base(axis, f"{name}{suffix} = {latest}", "Elapsed host time [s]", unit or "Ratio")
            finite = np.where(np.isfinite(values), values, np.nan)
            if np.any(np.isfinite(finite)):
                axis.plot(snapshot["time"], finite, ".-", markersize=3, linewidth=0.8, color="#0284c7")
                axis.yaxis.set_major_formatter(EngFormatter(unit=unit) if unit else ScalarFormatter(useOffset=False))
            else:
                self._empty(axis, "Not applicable / undefined" if len(values) else "Waiting for measurements")
