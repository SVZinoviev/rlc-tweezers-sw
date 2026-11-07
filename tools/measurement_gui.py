#!/usr/bin/env python3
"""Live serial U/I vector distributions, angular jitter, and RLC analysis."""

import argparse
from collections import deque
import csv
import math
from pathlib import Path
import queue
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import numpy as np
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg, NavigationToolbar2Tk
from serial.tools import list_ports

from measurement_analysis import (MeasurementHistory, PARAMETER_UNITS, RANGE_LABELS,
                                  Z_CALIBRATION_COUNT, ImpedanceCalibration, RANGE_GAINS, format_number)
from measurement_plots import MeasurementPlots
from measurement_stream import DEFAULT_AMPLITUDE_CODE, MeasurementStream, StreamSettings
from raw_measurement import LOG_SOURCE, RAW_SOURCE


class MeasurementApp:
    def __init__(self, root, args):
        self.root = root
        root.title("RLC vector analyzer")
        root.geometry("1380x1000")
        root.minsize(1050, 800)
        self.worker = None
        self.closing = False
        self.rejected = 0
        self.failure = None
        self.console_lines = deque(maxlen=100)
        self.history = MeasurementHistory(args.window, args.frequency, args.reference)
        self.latest_raw = None
        self.calibration_profiles = {}
        self.session_key = None
        self.session_range = args.gain_range
        self.session_source = LOG_SOURCE
        self.session_amplitude = getattr(args, "amplitude", DEFAULT_AMPLITUDE_CODE)
        self.port = tk.StringVar(value=args.port)
        self.baud = tk.StringVar(value=str(args.baud))
        self.gain_range = tk.StringVar(value=RANGE_LABELS[args.gain_range - 1])
        self.frequency = tk.StringVar(value=str(args.frequency))
        self.window = tk.StringVar(value=str(args.window))
        self.reference = tk.StringVar(value=str(args.reference))
        self.demo = tk.BooleanVar(value=args.demo)
        self.source = tk.StringVar(value=RAW_SOURCE if getattr(args, "source", "meas-log") == "raw" else LOG_SOURCE)
        self.raw_samples = tk.StringVar(value=str(getattr(args, "raw_samples", 512)))
        self.demo_fixture = tk.StringVar(value=getattr(args, "demo_fixture", "RC DUT"))
        self.noise_mode = tk.BooleanVar(value=getattr(args, "mux_off", False))
        self.amplitude = tk.StringVar(value=str(self.session_amplitude))
        self.model = tk.StringVar(value="Series")
        self.status = tk.StringVar(value="Ready — select settings and press Start")
        self.count = tk.StringVar(value="No measurements")
        self.z_value = tk.StringVar(value="Z = N/A")
        self.jitter_value = tk.StringVar(value="Angular jitter: I N/A · U N/A · U−I N/A")
        self.calibration_value = tk.StringVar()
        self.configuration_widgets = []
        self.canvases = {}
        self.metric_values = {}
        self._build_controls()
        self._build_readouts()
        ttk.Label(root, textvariable=self.status, anchor="w", padding=(12, 6)).pack(side="bottom", fill="x")
        self._build_statistics()
        self._build_plots()
        self._refresh()
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.poll_id = root.after(50, self._poll)
        if args.autostart:
            root.after(150, self.start)

    def _field(self, parent, label, variable, values=None, width=12, editable=False):
        box = ttk.Frame(parent)
        box.pack(side="left", padx=(0, 12))
        ttk.Label(box, text=label).pack(anchor="w")
        if values is None:
            widget = ttk.Entry(box, textvariable=variable, width=width)
        else:
            widget = ttk.Combobox(box, textvariable=variable, values=values, width=width,
                                  state="normal" if editable else "readonly")
        widget.pack()
        self.configuration_widgets.append((widget, "normal" if values is None or editable else "readonly"))
        return widget

    def _build_controls(self):
        header = ttk.Frame(self.root, padding=(12, 10))
        header.pack(fill="x")
        ttk.Label(header, text="RLC vector analyzer", font=("TkDefaultFont", 17, "bold")).pack(side="left")
        ttk.Label(header, text="Live measurements · rolling statistics", foreground="#64748b").pack(side="right")
        controls = ttk.Frame(self.root, padding=(12, 0, 12, 8))
        controls.pack(fill="x")
        self.port_widget = self._field(controls, "Serial port", self.port, self._ports(), width=19, editable=True)
        refresh = ttk.Button(controls, text="↻", width=3, command=self._refresh_ports)
        refresh.pack(side="left", padx=(0, 12), pady=(16, 0))
        self.configuration_widgets.append((refresh, "normal"))
        self._field(controls, "Baud", self.baud, width=9)
        self._field(controls, "Range / PGA gain", self.gain_range, RANGE_LABELS, width=23)
        self._field(controls, "Frequency [Hz]", self.frequency, ("100", "1000", "10000"), width=9)
        self.start_button = ttk.Button(controls, text="Start", command=self.start)
        self.start_button.pack(side="left", padx=(4, 6), pady=(16, 0))
        self.stop_button = ttk.Button(controls, text="Stop", command=self.stop, state="disabled")
        self.stop_button.pack(side="left", pady=(16, 0))
        settings = ttk.Frame(self.root, padding=(12, 0, 12, 8))
        settings.pack(fill="x")
        self._field(settings, "Statistics window [measurements]", self.window, width=12)
        self._field(settings, "Reference resistance [Ω]", self.reference, width=12)
        model_box = ttk.Frame(settings)
        model_box.pack(side="left", padx=(0, 12))
        ttk.Label(model_box, text="Equivalent circuit").pack(anchor="w")
        model = ttk.Combobox(model_box, textvariable=self.model, values=("Series", "Parallel"),
                             state="readonly", width=12)
        model.pack()
        model.bind("<<ComboboxSelected>>", lambda event: self._refresh())
        demo = ttk.Checkbutton(settings, text="Demo (simulated data)", variable=self.demo)
        demo.pack(side="left", padx=12, pady=(16, 0))
        self.configuration_widgets.append((demo, "normal"))
        ttk.Button(settings, text="Export window CSV", command=self.export_csv).pack(side="right", pady=(16, 0))
        ttk.Button(settings, text="Console details", command=self.show_console).pack(
            side="right", padx=8, pady=(16, 0))
        acquisition = ttk.Frame(self.root, padding=(12, 0, 12, 8))
        acquisition.pack(fill="x")
        self._field(acquisition, "Data source", self.source, (LOG_SOURCE, RAW_SOURCE), width=12)
        self._field(acquisition, "ADC points/channel", self.raw_samples, (32, 64, 128, 256, 512, 1024), width=9)
        self._field(acquisition, "Demo fixture", self.demo_fixture, ("RC DUT", "Short", "Open"), width=10)
        self.calibration_buttons = []
        for fixture, text in (("Short", "Calibrate Z short"), ("Open", "Calibrate Z open")):
            button = ttk.Button(acquisition, text=text, command=lambda fixture=fixture: self.calibrate_impedance(fixture))
            button.pack(side="left", padx=(4, 6), pady=(16, 0))
            self.calibration_buttons.append(button)
        ttk.Button(acquisition, text="Reset Z calibration", command=self.reset_calibration).pack(side="left", pady=(16, 0))
        self.raw_export_button = ttk.Button(acquisition, text="Export ADC CSV", command=self.export_raw_csv)
        self.raw_export_button.pack(side="right", pady=(16, 0))
        noise_controls = ttk.Frame(self.root, padding=(12, 0, 12, 8))
        noise_controls.pack(fill="x")
        self._field(noise_controls, "Excitation [0–4095 DAC p-p]", self.amplitude, width=10)
        noise = ttk.Checkbutton(noise_controls, text="PGA/ADC noise (MUX off)", variable=self.noise_mode)
        noise.pack(side="left")
        self.configuration_widgets.append((noise, "normal"))
        ttk.Label(noise_controls, text="Applied on Start · select Raw ADC to inspect noise waveforms",
                  foreground="#64748b").pack(side="left", padx=12)

    @staticmethod
    def _ports():
        return [port.device for port in list_ports.comports()]

    def _refresh_ports(self):
        self.port_widget.configure(values=self._ports())

    def _build_readouts(self):
        info = ttk.Frame(self.root, padding=(12, 0, 12, 6))
        info.pack(fill="x")
        ttk.Label(info, textvariable=self.z_value, font=("TkDefaultFont", 14, "bold")).pack(side="left")
        ttk.Label(info, textvariable=self.count).pack(side="right")
        ttk.Label(self.root, text=("Zm = Rref × U/I · Z = (Zm − Zshort)/(1 − Zm/Zopen) · "
                                   "U/I axes show gain-corrected ADC codes"),
                  foreground="#64748b", padding=(12, 0, 12, 4)).pack(anchor="w")
        cards = ttk.Frame(self.root, padding=(12, 2))
        cards.pack(fill="x")
        for name in PARAMETER_UNITS:
            card = ttk.LabelFrame(cards, text=name, padding=(10, 5))
            card.pack(side="left", fill="x", expand=True, padx=(0, 6))
            variable = tk.StringVar(value="N/A")
            self.metric_values[name] = variable
            ttk.Label(card, textvariable=variable, font=("TkDefaultFont", 12, "bold")).pack(anchor="w")
        ttk.Label(self.root, textvariable=self.jitter_value, padding=(12, 5)).pack(anchor="w")
        ttk.Label(self.root, textvariable=self.calibration_value, padding=(12, 0, 12, 4),
                  foreground="#64748b").pack(anchor="w")

    def _build_plots(self):
        self.plots = MeasurementPlots()
        self.notebook = ttk.Notebook(self.root)
        self.notebook.pack(fill="both", expand=True, padx=10, pady=4)
        for name, figure in self.plots.figures.items():
            frame = ttk.Frame(self.notebook)
            self.notebook.add(frame, text=name)
            canvas = FigureCanvasTkAgg(figure, master=frame)
            toolbar = NavigationToolbar2Tk(canvas, frame, pack_toolbar=False)
            toolbar.pack(side="bottom", fill="x")
            canvas.get_tk_widget().pack(side="top", fill="both", expand=True)
            self.canvases[name] = canvas
        self.notebook.bind("<<NotebookTabChanged>>", lambda event: self._refresh())

    def _build_statistics(self):
        columns = ("n", "mean_re", "sd_re", "mean_im", "sd_im", "amp", "amp_sd", "phase", "jitter")
        self.statistics = ttk.Treeview(self.root, columns=columns, height=4, selectmode="none")
        self.statistics.heading("#0", text="Vector")
        self.statistics.column("#0", width=95, stretch=False)
        titles = ("N", "Mean Re", "σ Re", "Mean Im", "σ Im", "Mean |v|", "σ |v|", "Mean angle [°]", "Circular σ [°]")
        for key, title in zip(columns, titles):
            self.statistics.heading(key, text=title)
            self.statistics.column(key, width=105, anchor="e")
        for key in ("I", "U", "Z", "U−I phase"):
            self.statistics.insert("", "end", iid=key, text=key)
        self.statistics.pack(side="bottom", fill="x", padx=12, pady=6)

    def _set_running(self, running):
        for widget, state in self.configuration_widgets:
            widget.configure(state="disabled" if running else state)
        self.start_button.configure(state="disabled" if running else "normal")
        self.stop_button.configure(state="normal" if running else "disabled")

    def start(self):
        if self.worker is not None:
            return
        try:
            history = MeasurementHistory(int(self.window.get()), int(self.frequency.get()),
                                         float(self.reference.get()), mux_enabled=not self.noise_mode.get())
            settings = StreamSettings(self.port.get().strip(), int(self.baud.get()),
                                      RANGE_LABELS.index(self.gain_range.get()) + 1,
                                      history.frequency, self.demo.get(), self.source.get(),
                                      int(self.raw_samples.get()), self.demo_fixture.get(),
                                      mux_enabled=history.mux_enabled, amplitude_code=int(self.amplitude.get()))
        except ValueError as error:
            messagebox.showerror("Invalid measurement settings", str(error), parent=self.root)
            return
        self.history = history
        self.session_range = settings.gain_range
        self.session_source = settings.source
        self.session_amplitude = settings.amplitude_code
        self.session_key = ("demo" if settings.demo else settings.port,
                            settings.source, settings.frequency, settings.gain_range, history.reference,
                            settings.mux_enabled, settings.amplitude_code)
        self.history.calibration = self.calibration_profiles.setdefault(self.session_key, ImpedanceCalibration())
        self.latest_raw = None
        self.rejected = 0
        self.failure = None
        self.console_lines.clear()
        self.worker = MeasurementStream(settings)
        self._set_running(True)
        self.status.set("Starting…")
        self._refresh()
        if settings.source == RAW_SOURCE:
            self.notebook.select(3)
        self.worker.start()

    def stop(self):
        if self.worker is not None:
            self.status.set("Stopping logging and closing serial port…")
            self.stop_button.configure(state="disabled")
            self.worker.stop()

    def _poll(self):
        changed = False
        if self.worker is not None:
            for _ in range(100):
                try:
                    kind, payload = self.worker.events.get_nowait()
                except queue.Empty:
                    break
                if kind == "measurement":
                    self.history.append(payload)
                    changed = True
                    prefix = "DEMO — " if self.worker.settings.demo else ""
                    self.status.set(prefix + ("Streaming" if self.history.mux_enabled else
                                             "PGA/ADC noise — MUX off"))
                elif kind == "raw":
                    self.latest_raw = payload
                    self.history.append(payload.measurement(self.session_range))
                    changed = True
                    clipped = payload.current.near_rail or payload.voltage.near_rail
                    prefix = "DEMO — " if self.worker.settings.demo else ""
                    mode = "Raw ADC" if self.history.mux_enabled else "PGA/ADC noise — MUX off"
                    self.status.set(prefix + mode + (" near rail: adjust range; impedance undefined" if clipped else
                                                      " — I/U buffers captured sequentially"))
                elif kind == "rejected":
                    self.rejected += 1
                    self.console_lines.append("Rejected measurement: " + payload)
                    changed = True
                elif kind == "console":
                    self.console_lines.append(payload)
                elif kind == "status":
                    self.status.set(payload)
                elif kind == "error":
                    self.failure = payload
                    self.console_lines.append("ERROR: " + payload)
                    self.status.set("Error: " + payload)
                elif kind == "done":
                    self.worker = None
                    self._set_running(False)
                    if self.failure is None:
                        self.status.set("Stopped — captured measurements retained")
                    break
        if changed and not self.closing:
            self._refresh()
        if self.closing and self.worker is None:
            self._destroy()
            return
        self.poll_id = self.root.after(50, self._poll)

    def _refresh(self):
        snapshot = self.history.snapshot(self.model.get())
        snapshot["raw_capture"] = self.latest_raw
        calibration = self.history.calibration
        self.calibration_value.set(f"Z calibration [{self.session_source}, {self.history.frequency} Hz, "
            f"range {self.session_range}, amplitude {self.session_amplitude}]: Short {self._format_z(calibration.z_short)} · "
            f"Open {self._format_z(calibration.z_open)} · Last {Z_CALIBRATION_COUNT} pairs per standard")
        if not self.history.mux_enabled:
            self.calibration_value.set("MUX off — PGA/ADC noise capture; impedance and Z calibration unavailable")
        for button in self.calibration_buttons:
            button.configure(state="normal" if self.history.mux_enabled and
                             len(self.history.samples) >= Z_CALIBRATION_COUNT else "disabled")
        self.raw_export_button.configure(state="normal" if self.latest_raw is not None else "disabled")
        size = len(self.history.samples)
        self.count.set(f"Window {size}/{self.history.samples.maxlen} · "
                       f"Total {self.history.total} · Rejected {self.rejected}")
        z = snapshot["impedance"][-1] if size else complex(math.nan, math.nan)
        if np.isfinite(z):
            sign = "+" if z.imag >= 0 else "−"
            self.z_value.set(f"Z = {z.real:.7g} {sign} j{abs(z.imag):.7g} Ω   |Z| = {format_number(abs(z), 'Ω')}")
        else:
            self.z_value.set("Z = N/A — invalid ratio or calibration pole" if size else "Z = N/A")
        if not self.history.mux_enabled:
            self.z_value.set("Z = N/A — MUX off (PGA/ADC noise)")
        for name, values in snapshot["parameters"].items():
            self.metric_values[name].set(format_number(values[-1], PARAMETER_UNITS[name]) if size else "N/A")
        for key, stats in snapshot["statistics"].items():
            self.statistics.item(key, values=(stats["count"], format_number(stats["mean"].real),
                format_number(stats["std_re"]), format_number(stats["mean"].imag),
                format_number(stats["std_im"]), format_number(stats["magnitude_mean"]),
                format_number(stats["magnitude_std"]), format_number(stats["phase_mean"]),
                format_number(stats["jitter"])))
        relative = snapshot["phase_difference"]
        self.statistics.item("U−I phase", values=(int(np.count_nonzero(np.isfinite(relative["residuals"]))),
            "", "", "", "", "", "", format_number(relative["phase_mean"]), format_number(relative["jitter"])))
        self.jitter_value.set("Angular jitter (circular σ): I " +
            format_number(snapshot["statistics"]["I"]["jitter"], "°") + " · U " +
            format_number(snapshot["statistics"]["U"]["jitter"], "°") + " · U−I " +
            format_number(relative["jitter"], "°"))
        selected = self.notebook.tab(self.notebook.select(), "text")
        # All samples enter the model. Only the visible tab needs painting;
        # selecting another tab renders the latest complete snapshot immediately.
        self.plots.render(selected, snapshot, self.model.get())
        self.canvases[selected].draw_idle()

    def calibrate_impedance(self, fixture):
        try:
            if not self.history.mux_enabled:
                raise ValueError("Z calibration requires connected I/U inputs; disable noise mode and start a new session")
            if self.latest_raw is not None:
                channel = self.latest_raw.current if fixture == "Short" else self.latest_raw.voltage
                if channel.r_squared < 0.9:
                    raise ValueError("Reference sine fit is poor; check settling, noise, and ADC trigger timing")
            standard = self.history.calibration.calibrate(fixture, self.history.samples,
                                                          self.session_range, self.history.reference)
        except ValueError as error:
            messagebox.showerror("Impedance calibration failed", str(error), parent=self.root)
            return
        self.status.set(f"{fixture} Z standard saved locally: {self._format_z(standard)}")
        self._refresh()

    def reset_calibration(self):
        self.history.calibration.reset()
        self._refresh()
        self.status.set("Z calibration cleared for this session's source, frequency, range, and reference resistor")

    @staticmethod
    def _format_z(value):
        if value is None:
            return "unset"
        if np.isinf(value):
            return "∞ Ω"
        sign = "+" if value.imag >= 0 else "−"
        return f"{value.real:.5g} {sign} j{abs(value.imag):.5g} Ω"

    def export_csv(self):
        if not self.history.samples:
            messagebox.showinfo("No measurements", "Start a session before exporting.", parent=self.root)
            return
        filename = filedialog.asksaveasfilename(parent=self.root, defaultextension=".csv",
                                                filetypes=[("CSV", "*.csv")], initialfile="rlc-measurements.csv")
        if not filename:
            return
        snapshot = self.history.snapshot(self.model.get())
        try:
            with Path(filename).open("w", newline="", encoding="utf-8") as handle:
                writer = csv.writer(handle)
                writer.writerow(("elapsed_s", "frequency_hz", "range", "reference_ohm", "model",
                    "i_re_codes", "i_im_codes", "u_re_codes", "u_im_codes", "z_re_ohm", "z_im_ohm",
                    "r_ohm", "x_ohm", "c_f", "l_h", "q", "d", "source",
                    "z_measured_re_ohm", "z_measured_im_ohm", "z_short_re_ohm", "z_short_im_ohm",
                    "y_open_re_s", "y_open_im_s", "mux_enabled", "excitation_amplitude_code"))
                for index, sample in enumerate(self.history.samples):
                    z = snapshot["impedance"][index]
                    current, voltage = snapshot["current"][index], snapshot["voltage"][index]
                    measured = snapshot["measured_impedance"][index]
                    writer.writerow((sample.elapsed, self.history.frequency, self.session_range,
                        self.history.reference, self.model.get(), current.real, current.imag,
                        voltage.real, voltage.imag, z.real, z.imag,
                        *(values[index] for values in snapshot["parameters"].values()), self.session_source,
                        measured.real, measured.imag, *self.history.calibration.metadata(), self.history.mux_enabled,
                        self.session_amplitude))
            self.status.set(f"Exported {len(self.history.samples)} measurements to {filename}")
        except OSError as error:
            messagebox.showerror("Export failed", str(error), parent=self.root)

    def export_raw_csv(self):
        if self.latest_raw is None:
            return
        filename = filedialog.asksaveasfilename(parent=self.root, defaultextension=".csv",
            filetypes=[("CSV", "*.csv")], initialfile="rlc-raw-adc.csv")
        if not filename:
            return
        capture = self.latest_raw
        gain_i, gain_u = RANGE_GAINS[self.session_range - 1]
        try:
            with Path(filename).open("w", newline="", encoding="utf-8") as handle:
                writer = csv.writer(handle)
                writer.writerow(("index", "channel_time_offset_s", "i_raw", "u_raw", "i_fit", "u_fit",
                    "frequency_hz", "range", "gain_i", "gain_u", "reference_ohm",
                    "z_short_re_ohm", "z_short_im_ohm", "y_open_re_s", "y_open_im_s", "mux_enabled",
                    "excitation_amplitude_code"))
                for index, (current, voltage) in enumerate(zip(capture.current.samples, capture.voltage.samples)):
                    writer.writerow((index, index / (8 * self.history.frequency), current, voltage,
                        capture.current.fitted[index], capture.voltage.fitted[index], self.history.frequency,
                        self.session_range, gain_i, gain_u, self.history.reference,
                        *self.history.calibration.metadata(), self.history.mux_enabled, self.session_amplitude))
            self.status.set(f"Exported latest raw I/U buffers to {filename}")
        except OSError as error:
            messagebox.showerror("Export failed", str(error), parent=self.root)

    def show_console(self):
        window = tk.Toplevel(self.root)
        window.title("Recent console details")
        text = tk.Text(window, width=110, height=22, wrap="word")
        text.pack(fill="both", expand=True)
        text.insert("end", "\n".join(self.console_lines) or "No console messages yet.")
        text.configure(state="disabled")

    def close(self):
        self.closing = True
        if self.worker is None:
            self._destroy()
        else:
            self.stop()

    def _destroy(self):
        self.root.after_cancel(self.poll_id)
        # Finish scheduled Matplotlib idle draws before their Tk widgets vanish.
        self.root.update_idletasks()
        self.root.destroy()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--range", dest="gain_range", type=int, choices=range(1, 8), default=4)
    parser.add_argument("--frequency", type=int, choices=(100, 1000, 10000), default=1000)
    parser.add_argument("--window", type=int, default=500)
    parser.add_argument("--reference", type=float, default=1600.0, help="Reference resistor in ohms")
    parser.add_argument("--demo", action="store_true", help="Simulate a 1 kΩ + 100 nF series RC")
    parser.add_argument("--source", choices=("meas-log", "raw"), default="meas-log")
    parser.add_argument("--samples", dest="raw_samples", type=int, default=512, help="Raw ADC points per channel")
    parser.add_argument("--demo-fixture", choices=("RC DUT", "Short", "Open"), default="RC DUT")
    parser.add_argument("--mux-off", action="store_true", help="Disconnect PGA inputs for ADC/PGA noise capture")
    parser.add_argument("--amplitude", type=int, default=DEFAULT_AMPLITUDE_CODE,
                        help="Excitation peak-to-peak DAC span, 0..4095 (default: 2730, existing 1 V setting)")
    parser.add_argument("--autostart", action="store_true", help="Start immediately after opening the window")
    args = parser.parse_args(argv)
    try:
        MeasurementHistory(args.window, args.frequency, args.reference)
        StreamSettings(args.port, args.baud, args.gain_range, args.frequency, args.demo,
                       RAW_SOURCE if args.source == "raw" else LOG_SOURCE, args.raw_samples, args.demo_fixture,
                       mux_enabled=not args.mux_off, amplitude_code=args.amplitude)
    except ValueError as error:
        parser.error(str(error))
    try:
        root = tk.Tk()
    except tk.TclError as error:
        print(f"Cannot open the graphical display: {error}", file=sys.stderr)
        return 1
    MeasurementApp(root, args)
    root.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
