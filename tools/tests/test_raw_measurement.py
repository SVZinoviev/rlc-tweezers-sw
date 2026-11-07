"""Raw ADC sine reconstruction, phase references, transport, and UI workflow."""

import argparse
import csv
import math
from pathlib import Path
import queue
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

import numpy as np
from matplotlib.backends.backend_agg import FigureCanvasAgg

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from measurement_analysis import Measurement, MeasurementHistory, ImpedanceCalibration, RANGE_GAINS
from measurement_plots import MeasurementPlots
from measurement_stream import MeasurementStream, StreamSettings
from raw_measurement import RAW_SOURCE, analyze_raw_capture, fit_raw_channel
from test_measurement_gui import FakeSerial


def raw_points(vector, gain=1, count=128, dc=35000):
    angle = 2 * np.pi * np.arange(count) / 8
    return np.rint(dc + 2 * gain * (vector.real * np.sin(angle) + vector.imag * np.cos(angle))).astype(np.int32)


class RawAnalysisTests(unittest.TestCase):
    def test_signed_phase_dc_and_all_range_gains(self):
        current, voltage = 1000 + 200j, 300 - 700j
        for selected, (gain_i, gain_u) in enumerate(RANGE_GAINS, 1):
            capture = analyze_raw_capture(1, raw_points(current, gain_i), raw_points(voltage, gain_u, dc=-900000))
            record = capture.measurement(selected)
            self.assertAlmostEqual(record.current.real, current.real, delta=0.1)
            self.assertAlmostEqual(record.current.imag, current.imag, delta=0.1)
            self.assertAlmostEqual(record.voltage.real, voltage.real, delta=0.1)
            self.assertAlmostEqual(record.voltage.imag, voltage.imag, delta=0.1)
            self.assertAlmostEqual(capture.voltage.dc, -900000, places=5)
            self.assertGreater(capture.current.r_squared, 0.99999)

    def test_rc_parameters_at_every_excitation_frequency(self):
        for frequency in (100, 1000, 10000):
            expected = 1000 - 1j / (2 * np.pi * frequency * 100e-9)
            current = 80000 * np.exp(0.4j)
            capture = analyze_raw_capture(0, raw_points(current), raw_points(current * expected / 1600))
            history = MeasurementHistory(frequency=frequency)
            history.append(capture.measurement(4))
            snapshot = history.snapshot()
            self.assertAlmostEqual(snapshot["impedance"][0].real, 1000, delta=0.05)
            self.assertAlmostEqual(snapshot["parameters"]["C"][0], 100e-9, delta=1e-11)

    def test_dc_only_current_is_exactly_zero(self):
        capture = analyze_raw_capture(0, np.full(64, 10000), raw_points(10000, count=64))
        self.assertEqual(capture.current.vector, 0)
        history = MeasurementHistory()
        history.append(capture.measurement(4))
        self.assertFalse(np.isfinite(history.snapshot()["impedance"][0]))

    def test_clipped_waveform_remains_available_but_impedance_is_invalid(self):
        values = raw_points(4000000)
        values[0] = -8388608
        capture = analyze_raw_capture(0, values, raw_points(10000))
        self.assertEqual(capture.current.near_rail, 1)
        self.assertEqual(capture.current.samples[0], -8388608)
        self.assertFalse(np.isfinite(capture.measurement(4).current))

    def test_invalid_capture_sizes_and_values(self):
        for samples in (np.zeros(31), np.zeros(33), np.zeros(1032), np.full(64, np.nan), np.full(64, 8388608)):
            with self.subTest(count=len(samples)), self.assertRaises(ValueError):
                fit_raw_channel(samples)
        with self.assertRaises(ValueError):
            analyze_raw_capture(0, np.zeros(64), np.zeros(128))
        with self.assertRaises(ValueError):
            StreamSettings(source=RAW_SOURCE, raw_samples=63)

    def test_z_standards_restore_impedance_without_modifying_vectors(self):
        z_short, y_open = 0.8 + 0.15j, 1 / 3.2e6 + 1e-6j
        short = [Measurement(k, 10000 * np.exp(k * 1j),
                             10000 * np.exp(k * 1j) * z_short / 1600) for k in range(5)]
        opened = [Measurement(k, 10000 * np.exp(k * 1j) * 1600 * y_open,
                              10000 * np.exp(k * 1j)) for k in range(5)]
        for fixtures in (("Short", "Open"), ("Open", "Short")):
            calibration = ImpedanceCalibration()
            for fixture in fixtures:
                calibration.calibrate(fixture, short if fixture == "Short" else opened, 4, 1600)
            np.testing.assert_allclose(calibration.correct([1234 + 500j]),
                                       [(1234 + 500j - z_short) / (1 - (1234 + 500j) * y_open)])
        self.assertAlmostEqual(calibration.z_short, z_short)
        self.assertAlmostEqual(calibration.z_open, 1 / y_open)
        # Capturing a standard again uses uncorrected data, never cascades correction.
        calibration.calibrate("Short", short, 4, 1600)
        self.assertAlmostEqual(calibration.z_short, z_short)
        history = MeasurementHistory()
        history.calibration = calibration
        expected = 1000 - 500j
        measured = (expected + z_short) / (1 + expected * y_open)
        record = Measurement(0, 10000 * np.exp(0.3j), 10000 * np.exp(0.3j) * measured / 1600)
        history.append(record)
        snapshot = history.snapshot()
        np.testing.assert_allclose(snapshot["impedance"], [expected])
        np.testing.assert_allclose(snapshot["measured_impedance"], [measured])
        np.testing.assert_allclose(snapshot["current"], [record.current])
        np.testing.assert_allclose(snapshot["voltage"], [record.voltage])
        self.assertAlmostEqual(snapshot["parameters"]["R"][0], expected.real)
        self.assertAlmostEqual(snapshot["parameters"]["C"][0], 1 / (2 * np.pi * history.frequency * 500))
        self.assertAlmostEqual(snapshot["parameters"]["Q"][0], 0.5)
        self.assertAlmostEqual(snapshot["statistics"]["Z"]["mean"], expected)
        self.assertEqual(history.samples[0].current, record.current)

    def test_wrong_weak_unstable_or_missing_z_standard_is_rejected(self):
        fixtures = (
            ("Short", [Measurement(k, 10000, 10000) for k in range(5)]),
            ("Open", [Measurement(k, 10000, 10000) for k in range(5)]),
            ("Short", [Measurement(k, 1, 0) for k in range(5)]),
            ("Short", [Measurement(k, 10000, 0) for k in range(4)]),
            ("Short", [Measurement(k, complex(math.nan, math.nan), 0) for k in range(5)]),
            ("Short", [Measurement(k, 10000, 50 if k == 0 else 0) for k in range(5)]),
        )
        for fixture, records in fixtures:
            profile = ImpedanceCalibration()
            with self.subTest(fixture=fixture), self.assertRaises(ValueError):
                profile.calibrate(fixture, records, 4, 1600)
            self.assertIsNone(profile.z_short)
            self.assertIsNone(profile.y_open)
        for reference in (0, -1, math.nan, math.inf):
            with self.assertRaises(ValueError):
                ImpedanceCalibration().calibrate("Short", fixtures[0][1], 4, reference)

    def test_ideal_standards_common_phase_and_correction_poles(self):
        profile = ImpedanceCalibration()
        short = [Measurement(k, 10000 * np.exp(k * 1j), 0) for k in range(5)]
        opened = [Measurement(k, 0, 10000 * np.exp(k * 1j)) for k in range(5)]
        profile.calibrate("Short", short, 4, 1600)
        profile.calibrate("Open", opened, 4, 1600)
        self.assertEqual(profile.z_short, 0)
        self.assertTrue(math.isinf(profile.z_open.real))
        np.testing.assert_allclose(profile.correct([100 + 200j, 0]), [100 + 200j, 0])
        self.assertFalse(np.isfinite(profile.correct([complex(math.nan, math.nan)])[0]))
        pole = ImpedanceCalibration(z_short=0.8 + 0.1j, y_open=1e-6 - 1e-6j)
        corrected = pole.correct([pole.z_short, pole.z_open, pole.z_open * (1 + 1e-14)])
        self.assertAlmostEqual(corrected[0], 0)
        self.assertFalse(np.isfinite(corrected[1]) or np.isfinite(corrected[2]))

    def test_single_standard_corrections_and_reset(self):
        measured = np.array([100 + 20j, 200 - 30j])
        profile = ImpedanceCalibration(z_short=0.8 + 0.1j)
        np.testing.assert_allclose(profile.correct(measured), measured - profile.z_short)
        profile = ImpedanceCalibration(y_open=1e-6 + 2e-6j)
        np.testing.assert_allclose(profile.correct(measured), measured / (1 - measured * profile.y_open))
        profile.reset()
        self.assertEqual(profile.metadata(), ("", "", "", ""))
        np.testing.assert_array_equal(profile.correct(measured), measured)

    def test_open_averages_admittance_and_uses_recent_samples(self):
        profile = ImpedanceCalibration()
        records = [Measurement(0, 10000, 10000)]  # Outside the selected last-five window.
        currents = np.array([2.5, 2.75, 3, 3.25, 3.5])
        records += [Measurement(k + 1, float(current), 10000) for k, current in enumerate(currents)]
        profile.calibrate("Open", records, 4, 1600)
        self.assertAlmostEqual(profile.y_open, np.mean(currents) / 16000000)

    def test_waveform_view_with_fits_and_quality(self):
        capture = analyze_raw_capture(0, raw_points(20000 + 1000j), raw_points(50000 - 30000j))
        history = MeasurementHistory()
        history.append(capture.measurement(4))
        snapshot = history.snapshot()
        snapshot["raw_capture"] = capture
        plots = MeasurementPlots()
        plots.render("Raw ADC", snapshot)
        FigureCanvasAgg(plots.figures["Raw ADC"]).draw()
        for axis in plots.axes["Raw ADC"]:
            self.assertEqual(len(axis.lines), 2)
            self.assertIn("near-rail points=0", axis.get_title())


class RawSerial(FakeSerial):
    def __init__(self, failure=None):
        super().__init__()
        self.failure = failure

    def write(self, data):
        command = data.decode().strip()
        if not command.startswith("adc-raw "):
            return super().write(data)
        self.commands.append(command)
        _, channel, count = command.split()
        values = raw_points(80000 if channel == "i" else 50000 - 30000j, count=int(count))
        rows = "\r\n".join(f"{index},{value}" for index, value in enumerate(values))
        frame = (f"{command}\r\n>\x00ADC_RAW_BEGIN channel={channel} count={count}\r\n"
                 f"index,raw\r\n{rows}\r\nADC_RAW_END\r\n")
        if self.failure == "index":
            frame = frame.replace("1,", "999,", 1)
        elif self.failure == "truncated":
            frame = frame.replace("ADC_RAW_END", "")
        elif self.failure == "failed":
            frame = "[ADC_RAW] Capture failed\r\n"
        self.buffer += frame.encode()
        return len(data)

    def read(self, count):
        time.sleep(0.0001)
        return super().read(count)


class RawTransportTests(unittest.TestCase):
    def capture(self, device, *, mux_enabled=True, amplitude_code=2730):
        worker = MeasurementStream(StreamSettings(source=RAW_SOURCE, raw_samples=64, mux_enabled=mux_enabled,
                                                 amplitude_code=amplitude_code),
                                   serial_factory=lambda **kwargs: device)
        worker.QUIET_SECONDS = 0.005
        worker.COMMAND_TIMEOUT = 0.1
        worker.RAW_TIMEOUT = 0.1
        events = []
        worker.start()
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            try:
                event = worker.events.get(timeout=0.1)
            except queue.Empty:
                continue
            events.append(event)
            if event[0] == "raw":
                worker.stop()
            if event[0] == "done":
                break
        worker.stop()
        worker.join(timeout=2)
        self.assertFalse(worker.is_alive())
        return events

    def test_raw_frames_replace_meas_log_and_are_gain_compensated(self):
        device = RawSerial()
        events = self.capture(device)
        captures = [data for kind, data in events if kind == "raw"]
        self.assertTrue(captures)
        self.assertEqual(len(captures[0].current.samples), 64)
        self.assertAlmostEqual(captures[0].measurement(4).current.real, 80000, delta=0.1)
        self.assertEqual(device.commands[:8], ["", "meas-log 0", "mux on", "amplitude 2730", "range 4", "freq 1000",
                                              "adc-raw i 64", "adc-raw u 64"])
        self.assertEqual(device.commands[-1], "meas-log 0")
        self.assertNotIn("meas-log 4294967295", device.commands)
        self.assertTrue(device.closed)
        self.assertNotIn("error", [kind for kind, _ in events])

    def test_noise_mode_sets_mux_before_raw_captures(self):
        device = RawSerial()
        events = self.capture(device, mux_enabled=False, amplitude_code=0)
        self.assertNotIn("error", [kind for kind, _ in events])
        self.assertTrue(any(kind == "raw" for kind, _ in events))
        self.assertEqual(device.commands[:8], ["", "meas-log 0", "mux off", "amplitude 0", "range 4", "freq 1000",
                                              "adc-raw i 64", "adc-raw u 64"])

    def test_missing_amplitude_confirmation_prevents_raw_capture(self):
        device = RawSerial()
        device.amplitude_confirmation = False
        events = self.capture(device)
        self.assertIn("error", [kind for kind, _ in events])
        self.assertFalse(any(command.startswith("adc-raw") for command in device.commands))
        self.assertTrue(device.closed)

    def test_missing_mux_confirmation_prevents_raw_capture(self):
        device = RawSerial()
        device.mux_confirmation = False
        events = self.capture(device, mux_enabled=False)
        self.assertIn("error", [kind for kind, _ in events])
        self.assertFalse(any(command.startswith("adc-raw") for command in device.commands))
        self.assertTrue(device.closed)

    def test_bad_partial_and_failed_frames_stop_cleanly(self):
        for failure in ("index", "truncated", "failed"):
            device = RawSerial(failure)
            events = self.capture(device)
            with self.subTest(failure=failure):
                self.assertIn("error", [kind for kind, _ in events])
                self.assertNotIn("raw", [kind for kind, _ in events])
                self.assertTrue(device.closed)


class RawTkTests(unittest.TestCase):
    def test_noise_and_amplitude_controls_profiles_readouts_and_exports(self):
        import tkinter as tk
        from measurement_gui import MeasurementApp
        try:
            root = tk.Tk()
        except tk.TclError as error:
            self.skipTest(f"Graphical display unavailable: {error}")
        root.withdraw()
        args = argparse.Namespace(window=30, frequency=1000, reference=1600, port="/dev/ttyACM0",
            baud=115200, gain_range=4, demo=True, autostart=False, source="raw", raw_samples=64)
        app = MeasurementApp(root, args)

        def finish_session():
            app.stop()
            deadline = time.monotonic() + 4
            while app.worker is not None and time.monotonic() < deadline:
                root.update()
                time.sleep(0.01)
            self.assertIsNone(app.worker)

        try:
            app.start()
            finish_session()
            normal_profile = app.history.calibration
            normal_profile.z_short = 0.8 + 0.1j
            app.amplitude.set("4096")
            with patch("measurement_gui.messagebox.showerror") as error:
                app.start()
                error.assert_called_once()
            self.assertIsNone(app.worker)
            app.amplitude.set("4095")
            app.start()
            self.assertEqual(app.worker.settings.amplitude_code, 4095)
            self.assertIsNot(app.history.calibration, normal_profile)
            self.assertIsNone(app.history.calibration.z_short)
            finish_session()
            app.noise_mode.set(True)
            app.amplitude.set("0")
            app.start()
            self.assertFalse(app.worker.settings.mux_enabled)
            self.assertEqual(app.worker.settings.amplitude_code, 0)
            self.assertIsNot(app.history.calibration, normal_profile)
            root.after(1500, app.stop)
            deadline = time.monotonic() + 6
            while (not app.history.total or app.worker is not None) and time.monotonic() < deadline:
                root.update()
                time.sleep(0.01)
            self.assertIsNone(app.worker)
            self.assertGreater(app.history.total, 0)
            self.assertLess(app.latest_raw.current.amplitude, 100)
            self.assertIn("MUX off", app.z_value.get())
            self.assertEqual(app.metric_values["R"].get(), "N/A")
            self.assertEqual(app.notebook.tab(app.notebook.select(), "text"), "Raw ADC")
            # Even after enough observations, a noise session cannot calibrate Z.
            for _ in range(5):
                app.history.append(app.latest_raw.measurement(4))
            app._refresh()
            self.assertTrue(all(str(button.cget("state")) == "disabled" for button in app.calibration_buttons))
            with patch("measurement_gui.messagebox.showerror") as error:
                app.calibrate_impedance("Short")
                error.assert_called_once()
            self.assertIsNone(app.history.calibration.z_short)
            app.amplitude.set("4095")  # Exports describe the captured session.
            with tempfile.TemporaryDirectory() as directory:
                for name, export in (("raw", app.export_raw_csv), ("window", app.export_csv)):
                    target = Path(directory) / f"{name}.csv"
                    with patch("measurement_gui.filedialog.asksaveasfilename", return_value=str(target)):
                        export()
                    with target.open() as handle:
                        rows = list(csv.DictReader(handle))
                    self.assertTrue(rows)
                    self.assertTrue(all(row["mux_enabled"] == "False" for row in rows))
                    self.assertTrue(all(row["excitation_amplitude_code"] == "0" for row in rows))
                    if name == "window":
                        self.assertTrue(math.isnan(float(rows[-1]["z_re_ohm"])))
            app.noise_mode.set(False)
            app.amplitude.set("2730")
            app.start()
            self.assertTrue(app.worker.settings.mux_enabled)
            self.assertIs(app.history.calibration, normal_profile)
            finish_session()
        finally:
            if app.worker:
                app.worker.stop()
                app.worker.join(timeout=2)
                app.worker = None
            app.close()

    def test_live_raw_z_calibration_profiles_and_csv(self):
        import tkinter as tk
        from measurement_gui import MeasurementApp
        try:
            root = tk.Tk()
        except tk.TclError as error:
            self.skipTest(f"Graphical display unavailable: {error}")
        root.withdraw()
        args = argparse.Namespace(window=50, frequency=1000, reference=1600, port="/dev/ttyACM0",
            baud=115200, gain_range=4, demo=True, autostart=False, source="raw", raw_samples=64,
            demo_fixture="Short")
        app = MeasurementApp(root, args)
        callback_errors = []
        root.report_callback_exception = lambda *error: callback_errors.append(error)

        def run_session(fixture, count):
            app.demo_fixture.set(fixture)
            app.start()
            root.after(3200, app.stop)
            deadline = time.monotonic() + 9
            while (app.history.total < count or app.worker is not None) and time.monotonic() < deadline:
                root.update()
                time.sleep(0.01)
            self.assertGreaterEqual(app.history.total, count)
            self.assertIsNone(app.worker)

        try:
            run_session("Short", 5)
            self.assertEqual(app.notebook.tab(app.notebook.select(), "text"), "Raw ADC")
            with patch("measurement_gui.messagebox.showerror", side_effect=AssertionError):
                app.calibrate_impedance("Short")
            self.assertIsNotNone(app.history.calibration.z_short)
            self.assertAlmostEqual(app.history.calibration.z_short.real, 0.8, delta=0.2)
            short_correction = app.history.calibration.z_short
            run_session("Open", 5)
            self.assertEqual(app.history.calibration.z_short, short_correction)
            with patch("measurement_gui.messagebox.showerror", side_effect=AssertionError):
                app.calibrate_impedance("Open")
            self.assertIsNotNone(app.history.calibration.y_open)
            self.assertAlmostEqual(app.history.calibration.y_open.real, 1 / 3.2e6, delta=1e-7)
            run_session("RC DUT", 1)
            self.assertIsNotNone(app.history.calibration.z_short)
            self.assertIsNotNone(app.history.calibration.z_open)
            z = app.history.snapshot()["impedance"][-1]
            self.assertAlmostEqual(z.real, 1000, delta=20)
            self.assertAlmostEqual(z.imag, -1591.55, delta=20)
            with tempfile.TemporaryDirectory() as directory:
                target = Path(directory) / "raw.csv"
                with patch("measurement_gui.filedialog.asksaveasfilename", return_value=str(target)):
                    app.export_raw_csv()
                with target.open() as handle:
                    rows = list(csv.DictReader(handle))
                self.assertEqual(len(rows), 64)
                self.assertEqual(int(rows[0]["range"]), 4)
                self.assertEqual(int(rows[0]["i_raw"]), app.latest_raw.current.samples[0])
                self.assertAlmostEqual(float(rows[0]["z_short_re_ohm"]), short_correction.real)
                self.assertNotIn("phase_i_deg", rows[0])
                window = Path(directory) / "window.csv"
                with patch("measurement_gui.filedialog.asksaveasfilename", return_value=str(window)):
                    app.export_csv()
                with window.open() as handle:
                    exported = list(csv.DictReader(handle))
                self.assertAlmostEqual(float(exported[-1]["z_re_ohm"]), z.real)
                self.assertIn("z_measured_re_ohm", exported[-1])
                self.assertNotIn("phase_u_deg", exported[-1])
            app.frequency.set("100")
            app.start()
            self.assertIsNone(app.history.calibration.z_short)
            self.assertIsNone(app.history.calibration.y_open)
            app.stop()
            deadline = time.monotonic() + 3
            while app.worker is not None and time.monotonic() < deadline:
                root.update()
                time.sleep(0.01)
            app.reset_calibration()
            self.assertEqual(app.history.calibration.metadata(), ("", "", "", ""))
            self.assertEqual(callback_errors, [])
        finally:
            if app.worker:
                app.worker.stop()
                app.worker.join(timeout=2)
                app.worker = None
            app.close()


if __name__ == "__main__":
    unittest.main()
