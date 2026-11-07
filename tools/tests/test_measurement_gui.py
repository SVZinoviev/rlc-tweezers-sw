"""Numerical, console transport, rendering, and optional Tk integration tests."""

import argparse
import csv
import math
import os
from pathlib import Path
import queue
import select
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from measurement_analysis import (Measurement, MeasurementHistory, circuit_parameters,
                                  circular_statistics, impedance_from_vectors,
                                  parse_measurement, vector_statistics)
from measurement_plots import MeasurementPlots
from measurement_stream import LineDecoder, LOG_COUNT, MeasurementStream, StreamSettings


LINE = ("0.42 [MSRMT] Im I: -2.000000 Re I: 4.000000 Im U: 6.000000 "
        "Re U: 8.000000, phi_I: -0.4, phi_U: 0.6, delta: -1.0 \n\r")


def collect_events(worker, timeout=2, measurements=None):
    events = []
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            event = worker.events.get(timeout=0.05)
        except queue.Empty:
            continue
        events.append(event)
        if measurements and sum(kind == "measurement" for kind, _ in events) >= measurements:
            worker.stop()
        if event[0] == "done":
            break
    worker.stop()
    worker.join(timeout=2)
    assert not worker.is_alive(), "Worker failed to stop"
    return events


class AnalysisTests(unittest.TestCase):
    def test_noise_session_preserves_vectors_and_suppresses_impedance(self):
        history = MeasurementHistory(mux_enabled=False)
        history.append(Measurement(0, 1 + 2j, 3 + 4j))
        snapshot = history.snapshot()
        np.testing.assert_array_equal(snapshot["current"], [1 + 2j])
        np.testing.assert_array_equal(snapshot["voltage"], [3 + 4j])
        self.assertFalse(np.any(np.isfinite(snapshot["impedance"])))
        self.assertFalse(np.any(np.isfinite(snapshot["measured_impedance"])))
        for values in snapshot["parameters"].values():
            self.assertTrue(np.all(np.isnan(values)))

    def test_console_labels_and_host_timestamp(self):
        record = parse_measurement(">\x00" + LINE, 12.5)
        self.assertEqual(record, Measurement(12.5, 4 - 2j, 8 + 6j))
        alternate = "Re U: +8e0 Im U: 6E0 Re I: 4 Im I: -2"
        self.assertEqual(parse_measurement(alternate, 0).current, 4 - 2j)
        self.assertIsNone(parse_measurement("[CAL] Started calibration", 0))

    def test_bad_fields_are_rejected(self):
        for bad in (LINE.replace("Im U: 6.000000", "Im U: nan"),
                    LINE.replace("Re I: 4.000000", "Re I: inf"),
                    LINE.replace("Im I: -2.000000", "Im I: bad"),
                    LINE.replace("Re U: 8.000000", "Re I: 8.000000"),
                    LINE.split("Re U:")[0]):
            with self.subTest(line=bad), self.assertRaises(ValueError):
                parse_measurement(bad, 0)

    def test_circular_jitter_across_phase_wrap(self):
        mean, sigma, residuals = circular_statistics(np.radians([179, -179]))
        self.assertAlmostEqual(abs(mean), 180)
        self.assertAlmostEqual(sigma, 1, places=3)
        np.testing.assert_allclose(sorted(residuals), [-1, 1])
        mean, sigma, _ = circular_statistics([0, math.pi])
        self.assertTrue(math.isnan(mean) and math.isnan(sigma))

    def test_vector_distribution_and_zero_phase(self):
        stats = vector_statistics([1 + 2j, 3 + 6j])
        self.assertEqual(stats["mean"], 2 + 4j)
        self.assertAlmostEqual(stats["std_re"], math.sqrt(2))
        self.assertAlmostEqual(stats["std_im"], math.sqrt(8))
        self.assertTrue(math.isnan(vector_statistics([0j])["jitter"]))
        self.assertEqual(vector_statistics([])["count"], 0)

    def test_impedance_already_compensated_vectors_and_zero_current(self):
        z = impedance_from_vectors([2 + 1j, 0, 4], [1, 1, 0], 1600)
        np.testing.assert_allclose(z[:2], [3200 + 1600j, 0])
        self.assertFalse(np.isfinite(z[-1]))

    def test_series_rc_and_rl(self):
        frequency = 1000
        omega = 2 * math.pi * frequency
        rc = circuit_parameters(np.array([1000 - 1j / (omega * 100e-9)]), frequency)
        self.assertAlmostEqual(rc["R"][0], 1000)
        self.assertAlmostEqual(rc["C"][0], 100e-9)
        self.assertTrue(math.isnan(rc["L"][0]))
        self.assertAlmostEqual(rc["Q"][0] * rc["D"][0], 1)
        rl = circuit_parameters(np.array([100 + 1j * omega * 0.01]), frequency)
        self.assertAlmostEqual(rl["L"][0], 0.01)
        self.assertTrue(math.isnan(rl["C"][0]))

    def test_parallel_rc_and_rl(self):
        omega = 2 * math.pi * 1000
        rc = circuit_parameters([1 / (1 / 1000 + 1j * omega * 100e-9)], 1000, "Parallel")
        self.assertAlmostEqual(rc["R"][0], 1000)
        self.assertAlmostEqual(rc["C"][0], 100e-9)
        rl = circuit_parameters([1 / (1 / 1000 - 1j / (omega * 0.01))], 1000, "Parallel")
        self.assertAlmostEqual(rl["L"][0], 0.01)

    def test_ideal_and_invalid_circuits(self):
        values = circuit_parameters([100, 1j, 0, -1 + 1j, complex(math.nan, math.nan)], 100)
        self.assertEqual(values["Q"][0], 0)
        self.assertTrue(math.isinf(values["D"][0]))
        self.assertTrue(math.isinf(values["Q"][1]))
        self.assertEqual(values["D"][1], 0)
        self.assertTrue(np.all(np.isnan(values["Q"][2:])))
        for frequency in (0, -1, math.nan, math.inf):
            with self.assertRaises(ValueError):
                circuit_parameters([1], frequency)

    def test_rolling_window_and_common_phase_rejection(self):
        history = MeasurementHistory(window=3)
        for index, phase in enumerate([178, 179, -179, -178]):
            current = np.exp(1j * np.radians(phase))
            history.append(Measurement(index, current, current * (1 + 2j)))
        snapshot = history.snapshot()
        self.assertEqual(history.total, 4)
        self.assertEqual(len(history.samples), 3)
        np.testing.assert_array_equal(snapshot["time"], [1, 2, 3])
        np.testing.assert_allclose(snapshot["impedance"], [1600 + 3200j] * 3)
        self.assertLess(snapshot["phase_difference"]["jitter"], 1e-5)
        for kwargs in (dict(window=1), dict(window=10001), dict(reference=0), dict(reference=math.inf)):
            with self.assertRaises(ValueError):
                MeasurementHistory(**kwargs)

    def test_fragmented_cr_lf_decoder(self):
        decoder = LineDecoder()
        lines = []
        data = (">\x00" + LINE + "range 4\r\n>\x00").encode()
        for byte in data:
            lines.extend(decoder.feed(bytes([byte])))
        self.assertEqual(parse_measurement(lines[0], 0).current, 4 - 2j)
        self.assertEqual(lines[1], "range 4")


class FakeSerial:
    def __init__(self, *, reject=False, no_prompt=False, no_data=False, ignored=False,
                 mux_confirmation=True, mux_ignored=False, amplitude_confirmation=True,
                 amplitude_ignored=False, **options):
        self.options = options
        self.commands = []
        self.buffer = b""
        self.closed = False
        self.reject = reject
        self.no_prompt = no_prompt
        self.no_data = no_data
        self.ignored = ignored
        self.mux_confirmation = mux_confirmation
        self.mux_ignored = mux_ignored
        self.amplitude_confirmation = amplitude_confirmation
        self.amplitude_ignored = amplitude_ignored

    @property
    def in_waiting(self):
        return len(self.buffer)

    def write(self, data):
        command = data.decode().strip()
        self.commands.append(command)
        response = command + "\r\n>\x00"
        if command.startswith("amplitude "):
            if self.amplitude_ignored:
                response += "[CAL] Calibration busy; command ignored\r\n"
            elif self.amplitude_confirmation:
                response += f"[WGEN] Amplitude code: {command.split()[1]}\r\n"
        if command in ("mux on", "mux off"):
            if self.mux_ignored:
                response += "[CAL] Calibration busy; command ignored\r\n"
            elif self.mux_confirmation:
                response += "[MUX] " + ("Automatic I/U switching enabled" if command == "mux on" else
                                          "Inputs disconnected; autorange disabled") + "\r\n"
        if self.reject and command.startswith("range"):
            response = "Usage: range <1...7,a>\r\n>"
        if self.ignored and command == f"meas-log {LOG_COUNT}":
            response += "[CAL] Calibration busy; command ignored\n\r"
        if command == f"meas-log {LOG_COUNT}" and not self.no_data:
            response += LINE.replace("6.000000", "nan") + LINE + LINE
        if not self.no_prompt:
            self.buffer += response.encode()
        return len(data)

    def read(self, count):
        if not self.buffer:
            time.sleep(0.002)
        count = min(count, 29)
        data, self.buffer = self.buffer[:count], self.buffer[count:]
        return data

    def close(self):
        self.closed = True


class StreamTests(unittest.TestCase):
    def worker(self, device, *, mux_enabled=True, amplitude_code=2730):
        worker = MeasurementStream(StreamSettings(mux_enabled=mux_enabled, amplitude_code=amplitude_code),
                                   serial_factory=lambda **options: device)
        worker.QUIET_SECONDS = 0.005
        worker.COMMAND_TIMEOUT = 0.05
        worker.NO_DATA_SECONDS = 0.1
        worker.start()
        return worker

    def test_commands_data_rejection_and_clean_shutdown(self):
        device = FakeSerial()
        worker = self.worker(device)
        events = collect_events(worker, measurements=2)
        self.assertEqual(sum(kind == "measurement" for kind, _ in events), 2)
        self.assertEqual(sum(kind == "rejected" for kind, _ in events), 1)
        self.assertNotIn("error", [kind for kind, _ in events])
        self.assertEqual(device.commands, ["", "meas-log 0", "mux on", "amplitude 2730", "range 4", "freq 1000",
                                            f"meas-log {LOG_COUNT}", "meas-log 0"])
        self.assertTrue(device.closed)

    def test_noise_mode_disconnects_before_starting_measurement_log(self):
        device = FakeSerial()
        events = collect_events(self.worker(device, mux_enabled=False), measurements=2)
        self.assertNotIn("error", [kind for kind, _ in events])
        self.assertEqual(device.commands, ["", "meas-log 0", "mux off", "amplitude 2730", "range 4", "freq 1000",
                                          f"meas-log {LOG_COUNT}", "meas-log 0"])

    def test_amplitude_limits_and_confirmation_before_logging(self):
        for code in (0, 1, 4095):
            with self.subTest(code=code):
                device = FakeSerial()
                events = collect_events(self.worker(device, amplitude_code=code), measurements=2)
                self.assertNotIn("error", [kind for kind, _ in events])
                self.assertLess(device.commands.index(f"amplitude {code}"),
                                device.commands.index(f"meas-log {LOG_COUNT}"))
        for code in (-1, 4096, 1.5, "2"):
            with self.subTest(code=code), self.assertRaises(ValueError):
                StreamSettings(amplitude_code=code)

    def test_unconfirmed_or_ignored_amplitude_prevents_acquisition(self):
        for options, expected in ((dict(amplitude_confirmation=False), "confirmation"),
                                  (dict(amplitude_ignored=True), "ignored")):
            with self.subTest(options=options):
                device = FakeSerial(**options)
                events = collect_events(self.worker(device))
                errors = [data for kind, data in events if kind == "error"]
                self.assertEqual(len(errors), 1)
                self.assertIn(expected, errors[0])
                self.assertNotIn(f"meas-log {LOG_COUNT}", device.commands)
                self.assertNotIn("range 4", device.commands)
                self.assertTrue(device.closed)

    def test_demo_amplitude_scales_vectors_and_zero_removes_tone(self):
        vectors = []
        for code in (0, 1365, 2730):
            worker = MeasurementStream(StreamSettings(demo=True, amplitude_code=code))
            worker.start()
            events = collect_events(worker, measurements=1)
            vectors.append(next(value for kind, value in events if kind == "measurement"))
        self.assertEqual(vectors[0].current, 0)
        self.assertEqual(vectors[0].voltage, 0)
        self.assertAlmostEqual(vectors[1].current * 2, vectors[2].current, places=5)
        self.assertAlmostEqual(vectors[1].voltage * 2, vectors[2].voltage, places=5)

    def test_mux_must_be_confirmed_before_any_acquisition(self):
        for mux_enabled in (True, False):
            for options, expected in ((dict(mux_confirmation=False), "confirmation"),
                                      (dict(mux_ignored=True), "ignored")):
                with self.subTest(mux_enabled=mux_enabled, options=options):
                    device = FakeSerial(**options)
                    events = collect_events(self.worker(device, mux_enabled=mux_enabled))
                    errors = [data for kind, data in events if kind == "error"]
                    self.assertEqual(len(errors), 1)
                    self.assertIn(expected, errors[0])
                    self.assertNotIn(f"meas-log {LOG_COUNT}", device.commands)
                    self.assertNotIn("range 4", device.commands)
                    self.assertTrue(device.closed)

    def test_console_rejection_timeout_and_silent_stream(self):
        for options, expected in ((dict(reject=True), "rejected"),
                                  (dict(no_prompt=True), "prompt"),
                                  (dict(no_data=True), "No valid measurements"),
                                  (dict(ignored=True), "ignored")):
            with self.subTest(options=options):
                device = FakeSerial(**options)
                events = collect_events(self.worker(device))
                errors = [payload for kind, payload in events if kind == "error"]
                self.assertEqual(len(errors), 1)
                self.assertIn(expected, errors[0])
                self.assertTrue(device.closed)
                self.assertEqual(device.commands[-1], "meas-log 0")

    def test_unavailable_port(self):
        def missing(**kwargs):
            raise OSError("Device not connected")
        worker = MeasurementStream(StreamSettings(), serial_factory=missing)
        worker.start()
        events = collect_events(worker)
        self.assertIn(("error", "Device not connected"), events)

    def test_demo_uses_same_measurement_model(self):
        worker = MeasurementStream(StreamSettings(demo=True))
        worker.start()
        events = collect_events(worker, measurements=2)
        measurements = [payload for kind, payload in events if kind == "measurement"]
        z = 1600 * measurements[-1].voltage / measurements[-1].current
        self.assertAlmostEqual(z.real, 1000, delta=5)
        self.assertLess(z.imag, 0)

    @unittest.skipUnless(hasattr(os, "openpty"), "POSIX pseudo-terminal required")
    def test_real_pyserial_over_pseudo_terminal(self):
        master, slave = os.openpty()
        path = os.ttyname(slave)
        finished = threading.Event()
        commands = []

        def emulate_console():
            pending = b""
            while not finished.is_set():
                readable, _, _ = select.select([master], [], [], 0.05)
                if not readable:
                    continue
                try:
                    pending += os.read(master, 4096)
                except OSError:
                    continue
                while b"\r" in pending:
                    command, pending = pending.split(b"\r", 1)
                    commands.append(command.decode())
                    response = command + b"\r\n>\x00"
                    if command == b"mux on":
                        response += b"[MUX] Automatic I/U switching enabled\r\n"
                    if command.startswith(b"amplitude "):
                        response += b"[WGEN] Amplitude code: " + command.split()[1] + b"\r\n"
                    if command == f"meas-log {LOG_COUNT}".encode():
                        response += LINE.encode()
                    os.write(master, response)

        emulator = threading.Thread(target=emulate_console, daemon=True)
        emulator.start()
        try:
            worker = MeasurementStream(StreamSettings(port=path, gain_range=2, frequency=100))
            worker.QUIET_SECONDS = 0.01
            worker.start()
            events = collect_events(worker, timeout=3, measurements=1)
            self.assertEqual(sum(kind == "measurement" for kind, _ in events), 1)
            self.assertNotIn("error", [kind for kind, _ in events])
            self.assertIn("range 2", commands)
            self.assertIn("freq 100", commands)
        finally:
            finished.set()
            emulator.join(timeout=1)
            os.close(master)
            os.close(slave)


class RenderingTests(unittest.TestCase):
    def test_every_view_empty_and_populated(self):
        plots = MeasurementPlots()
        history = MeasurementHistory(window=200)
        for name, figure in plots.figures.items():
            plots.render(name, history.snapshot())
            FigureCanvasAgg(figure).draw()
        rng = np.random.default_rng(6)
        for index in range(100):
            current = 40000 * np.exp(1j * rng.normal(0, 0.001))
            voltage = current * (1000 - 1591.55j) / 1600 * (1 + rng.normal(0, 0.001))
            history.append(Measurement(index * 0.75, current, voltage))
        history.append(Measurement(76, 0, 1))
        with tempfile.TemporaryDirectory() as directory:
            for model in ("Series", "Parallel"):
                for name, figure in plots.figures.items():
                    plots.render(name, history.snapshot(model), model)
                    target = Path(directory) / f"{model}-{name}.png"
                    figure.savefig(target)
                    self.assertGreater(target.stat().st_size, 5000)


class TkIntegrationTests(unittest.TestCase):
    def test_demo_updates_tabs_exports_and_stops(self):
        import tkinter as tk
        from measurement_gui import MeasurementApp
        try:
            root = tk.Tk()
        except tk.TclError as error:
            self.skipTest(f"Graphical display unavailable: {error}")
        root.withdraw()
        args = argparse.Namespace(window=30, frequency=1000, reference=1600, port="/dev/ttyACM0",
                                  baud=115200, gain_range=4, demo=True, autostart=False)
        app = MeasurementApp(root, args)
        callback_errors = []
        root.report_callback_exception = lambda *error: callback_errors.append(error)
        try:
            root.deiconify()
            root.update_idletasks()
            self.assertGreater(app.statistics.winfo_height(), 60)
            self.assertLess(app.statistics.winfo_y() + app.statistics.winfo_height(), root.winfo_height())
            root.withdraw()
            app.start()
            # Tk.update() can keep servicing idle redraws while a live producer
            # is running. Schedule Stop inside Tk rather than relying on the
            # outer Python loop to regain control first.
            root.after(2500, app.stop)
            deadline = time.monotonic() + 8
            while app.history.total < 3 and time.monotonic() < deadline:
                root.update()
                time.sleep(0.02)
            self.assertGreaterEqual(app.history.total, 3)
            self.assertIn("Z =", app.z_value.get())
            self.assertNotEqual(app.metric_values["C"].get(), "N/A")
            for index in (1, 2, 0):
                app.notebook.select(index)
                root.update()
            app.model.set("Parallel")
            app._refresh()
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "measurements.csv"
                with patch("measurement_gui.filedialog.asksaveasfilename", return_value=str(path)):
                    app.export_csv()
                with path.open() as handle:
                    rows = list(csv.DictReader(handle))
                self.assertEqual(len(rows), len(app.history.samples))
                self.assertEqual(rows[-1]["model"], "Parallel")
                self.assertEqual(rows[-1]["frequency_hz"], "1000")
            app.stop()
            deadline = time.monotonic() + 3
            while app.worker is not None and time.monotonic() < deadline:
                root.update()
                time.sleep(0.02)
            self.assertIsNone(app.worker)
            self.assertEqual(callback_errors, [])
        finally:
            if app.worker:
                app.worker.stop()
                app.worker.join(timeout=2)
                app.worker = None
            app.close()


if __name__ == "__main__":
    unittest.main()
