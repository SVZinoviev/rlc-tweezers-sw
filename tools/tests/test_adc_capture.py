"""Synthetic protocol and signal tests; these do not verify attached hardware."""

import contextlib
import importlib.util
import io
import json
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

import numpy as np


spec = importlib.util.spec_from_file_location("adc_capture", Path(__file__).parents[1] / "adc_capture.py")
adc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(adc)


def synthetic_channels(count=512):
    n = np.arange(count)
    return {
        "u": np.rint(120000 + 2000000 * np.sin(2 * np.pi * 0.10137 * n + 0.7)).astype(np.int32),
        "i": np.rint(-5000 + 10000 * np.sin(2 * np.pi * 0.10137 * n - 0.4)).astype(np.int32),
    }


def frame(channel, samples):
    rows = "\n\r".join(f"{index},{value}" for index, value in enumerate(samples))
    return f">ADC_RAW_BEGIN channel={channel} count={len(samples)}\r\nindex,raw\n\r{rows}\r\nADC_RAW_END\r\n"


class FakeSerial:
    """Echo console commands and split a valid device response into short reads."""

    def __init__(self, *args, **kwargs):
        self.buffer = b""
        self.commands = []

    def __enter__(self):
        return self

    def __exit__(self, *args):
        return False

    @property
    def in_waiting(self):
        return len(self.buffer)

    def reset_input_buffer(self):
        self.buffer = b""

    def flush(self):
        pass

    def write(self, command):
        text = command.decode("ascii").strip()
        self.commands.append(text)
        if text.startswith("adc-raw "):
            _, channel, count = text.split()
            response = text + "\r\n>\x00" + frame(channel, synthetic_channels(int(count))[channel])
        else:
            response = text + "\r\n>"
        self.buffer += response.encode("ascii")
        return len(command)

    def read(self, size):
        data, self.buffer = self.buffer[:min(size, 37)], self.buffer[min(size, 37):]
        return data


class CaptureTests(unittest.TestCase):
    def test_signed_limits_and_console_noise_before_frame(self):
        samples = np.array([adc.ADC_MIN, -1, 0, adc.ADC_MAX], dtype=np.int32)
        text = "echo adc-raw u 4\r\n>\n" + frame("u", samples)
        np.testing.assert_array_equal(adc.parse_capture(text, "u", 4), samples)

    def test_rejects_corrupt_or_incomplete_frames(self):
        good = frame("u", [3, -2, 1])
        bad_frames = [
            good.replace("channel=u", "channel=i"),
            good.replace("count=3", "count=2"),
            good.replace("1,-2", "2,-2"),
            good.replace("1,-2", "1,8388608"),
            good.replace("1,-2", "1,-8388609"),
            good.replace("1,-2", "1,noisy"),
            good.replace("1,-2", "unexpected log\r\n1,-2"),
            good.replace("1,-2\n\r", ""),
            good.replace("ADC_RAW_END", ""),
            "Usage: adc-raw <i|u> <1..1024>",
        ]
        for text in bad_frames:
            with self.subTest(text=text), self.assertRaises(adc.CaptureError):
                adc.parse_capture(text, "u", 3)

    def test_fits_off_bin_tone_and_independent_phase(self):
        summary, _ = adc.analyze(synthetic_channels())
        self.assertTrue(summary["matches_expectation"])
        self.assertAlmostEqual(summary["channels"]["u"]["frequency_cycles_per_sample"], 0.10137, places=6)
        self.assertGreater(summary["channels"]["u"]["sine_r_squared"], 0.999999)
        self.assertAlmostEqual(summary["i_to_u_sine_amplitude_ratio"], 0.005, places=5)

    def test_rejects_large_current_noise_and_flat_voltage(self):
        channels = synthetic_channels()
        channels["i"] = np.random.default_rng(123).integers(-1000000, 1000000, 512, dtype=np.int32)
        summary, _ = adc.analyze(channels)
        self.assertFalse(summary["matches_expectation"])
        self.assertFalse(summary["checks"]["i_total_ac_is_small"])
        channels["u"] = np.full(512, 1000, dtype=np.int32)
        summary, _ = adc.analyze(channels)
        self.assertFalse(summary["checks"]["u_has_visible_signal"])

    def test_clipping_is_flagged(self):
        channels = synthetic_channels()
        channels["u"][:3] = adc.ADC_MAX
        summary, _ = adc.analyze(channels)
        self.assertFalse(summary["checks"]["no_clipping"])

    def test_missing_device_is_a_clear_error(self):
        with tempfile.TemporaryDirectory() as directory:
            fake = types.SimpleNamespace(Serial=unittest.mock.Mock(side_effect=OSError("No serial device")))
            errors = io.StringIO()
            with patch.dict(sys.modules, {"serial": fake}), contextlib.redirect_stderr(errors):
                result = adc.main(["--output", str(Path(directory) / "missing")])
            self.assertEqual(result, 1)
            self.assertIn("No serial device", errors.getvalue())

    def test_full_capture_and_offline_plot(self):
        device = FakeSerial()
        serial_module = types.SimpleNamespace(Serial=lambda *args, **kwargs: device)
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "simulated"
            with patch.dict(sys.modules, {"serial": serial_module}), contextlib.redirect_stdout(io.StringIO()):
                result = adc.main(["--output", str(output), "--check", "--frequency", "1000", "--range", "4"])
            self.assertEqual(result, 0)
            self.assertEqual(device.commands, ["", "meas-log 0", "range 4", "freq 1000", "adc-raw u 512", "adc-raw i 512"])
            for channel, samples in synthetic_channels().items():
                np.testing.assert_array_equal(adc.load_samples(output / f"{channel}.csv"), samples)
            self.assertTrue((output / "adc.png").read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))
            self.assertIn("ADC_RAW_BEGIN", (output / "console.txt").read_text())
            self.assertTrue(json.loads((output / "summary.json").read_text())["matches_expectation"])
            with contextlib.redirect_stdout(io.StringIO()):
                result = adc.main(["--input", str(output), "--output", str(Path(directory) / "replot")])
            self.assertEqual(result, 0)


if __name__ == "__main__":
    unittest.main()
