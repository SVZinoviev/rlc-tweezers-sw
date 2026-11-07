"""Background serial acquisition. No GUI operations run in this thread."""

from dataclasses import dataclass
import math
import os
import queue
import threading
import time

import numpy as np

from measurement_analysis import RANGE_GAINS, parse_measurement
from adc_capture import CaptureError, parse_capture
from raw_measurement import LOG_SOURCE, RAW_SOURCE, analyze_raw_capture


LOG_COUNT = 4294967295
DEFAULT_AMPLITUDE_CODE = 2730


class StreamError(RuntimeError):
    pass


class Cancelled(Exception):
    pass


@dataclass(frozen=True)
class StreamSettings:
    port: str = "/dev/ttyACM0"
    baud: int = 115200
    gain_range: int = 4
    frequency: int = 1000
    demo: bool = False
    source: str = LOG_SOURCE
    raw_samples: int = 512
    demo_fixture: str = "RC DUT"
    mux_enabled: bool = True
    amplitude_code: int = DEFAULT_AMPLITUDE_CODE

    def __post_init__(self):
        if not self.port.strip() or self.baud <= 0:
            raise ValueError("Provide a serial port and positive baud rate")
        if self.gain_range not in range(1, 8) or self.frequency not in (100, 1000, 10000):
            raise ValueError("Invalid range or excitation frequency")
        if self.source not in (LOG_SOURCE, RAW_SOURCE):
            raise ValueError("Choose meas-log or Raw ADC as the data source")
        if self.raw_samples not in range(32, 1025, 8):
            raise ValueError("ADC samples/channel must be 32..1024, divisible by 8")
        if self.demo_fixture not in ("RC DUT", "Short", "Open"):
            raise ValueError("Invalid demo fixture")
        if not isinstance(self.amplitude_code, int) or not 0 <= self.amplitude_code <= 4095:
            raise ValueError("Excitation amplitude must be an integer from 0 to 4095 (peak-to-peak DAC span)")


class LineDecoder:
    """Handle partial reads, firmware LF/CR pairs, prompts, and embedded NULs."""

    def __init__(self):
        self.pending = ""

    def feed(self, data):
        self.pending += data.decode("ascii", errors="replace").replace("\x00", "").replace("\r", "\n")
        lines = self.pending.split("\n")
        self.pending = lines.pop()
        if len(self.pending) > 16384:
            raise StreamError("Console line exceeded 16 KiB; check baud rate/protocol")
        return [line.strip().lstrip(">").strip() for line in lines if line.strip().strip(">")]


class MeasurementStream(threading.Thread):
    COMMAND_TIMEOUT = 4.0
    QUIET_SECONDS = 1.5
    QUIET_TIMEOUT = 8.0
    NO_DATA_SECONDS = 8.0
    RAW_TIMEOUT = 8.0

    def __init__(self, settings, serial_factory=None):
        super().__init__(name="measurement-serial", daemon=True)
        self.settings = settings
        self.events = queue.Queue(maxsize=2048)
        self.stop_event = threading.Event()
        self.serial_factory = serial_factory

    def stop(self):
        self.stop_event.set()

    def _emit(self, kind, payload):
        self.events.put((kind, payload), timeout=0.1)

    def _read(self, port):
        return port.read(max(1, min(port.in_waiting, 4096)))

    def _command(self, port, command):
        if self.stop_event.is_set():
            raise Cancelled()
        self._emit("console", f"> {command}")
        port.write((command + "\r").encode("ascii"))
        deadline = time.monotonic() + self.COMMAND_TIMEOUT
        response = ""
        while time.monotonic() < deadline:
            if self.stop_event.is_set():
                raise Cancelled()
            response += self._read(port).decode("ascii", errors="replace").replace("\x00", "")
            if any(error in response for error in (
                    "Usage:", "Invalid value", "Unknown command", "not found", "command ignored")):
                raise StreamError(f"Console rejected {command!r}: {response[-300:]}")
            after_echo = response.split(command, 1)[1] if command and command in response else response
            if (not command or command in response) and ">" in after_echo:
                return response
            response = response[-16384:]
        raise StreamError(f"No console prompt after {command!r}; check port, baud, and firmware")

    def _wait_for_quiet(self, port):
        """The prompt acknowledges enqueueing, not application by measurement task.

        Stop old logging and wait beyond the current <1 s measurement cycle.
        Subsequent range/frequency/start commands are processed in FIFO order.
        """
        deadline = time.monotonic() + self.QUIET_TIMEOUT
        last_data = time.monotonic()
        while time.monotonic() - last_data < self.QUIET_SECONDS:
            if self.stop_event.is_set():
                raise Cancelled()
            if time.monotonic() > deadline:
                raise StreamError("Logging did not stop; close other console clients and retry")
            if self._read(port):
                last_data = time.monotonic()

    def _set_mux(self, port):
        command = "mux on" if self.settings.mux_enabled else "mux off"
        expected = ("Automatic I/U switching enabled" if self.settings.mux_enabled else
                    "Inputs disconnected; autorange disabled")
        self._confirmed_command(port, command, "MUX", expected)

    def _confirmed_command(self, port, command, module, expected):
        response = self._command(port, command)
        deadline = time.monotonic() + self.COMMAND_TIMEOUT
        decoder = LineDecoder()
        # The shell prompt only confirms enqueueing. Wait for the measurement
        # task's acknowledgement before collecting data with the new setting.
        while True:
            if self.stop_event.is_set():
                raise Cancelled()
            for line in decoder.feed(response.encode("ascii", errors="replace")):
                if "command ignored" in line:
                    raise StreamError(f"Device ignored {command!r}; finish calibration and retry")
                if any(error in line for error in ("Usage:", "Invalid", "Unknown command", "not found")):
                    raise StreamError(f"Console rejected {command!r}: {line}")
                if line.endswith(f"[{module}] {expected}"):
                    self._emit("console", line)
                    return
            if time.monotonic() >= deadline:
                raise StreamError(f"No device confirmation for {command!r}; "
                                  "install firmware supporting this command and retry")
            response = self._read(port).decode("ascii", errors="replace").replace("\x00", "")

    def _capture_channel(self, port, channel):
        command = f"adc-raw {channel} {self.settings.raw_samples}"
        self._emit("console", "> " + command)
        port.write((command + "\r").encode("ascii"))
        deadline = time.monotonic() + self.RAW_TIMEOUT
        text = ""
        while time.monotonic() < deadline:
            if self.stop_event.is_set():
                raise Cancelled()
            text += self._read(port).decode("ascii", errors="replace").replace("\x00", "")
            if any(error in text for error in ("Usage:", "Capture failed", "Invalid sample count", "command ignored")):
                raise StreamError(f"Raw {channel.upper()} capture failed: {text[-300:]}")
            if "ADC_RAW_END" in text:
                try:
                    return parse_capture(text, channel, self.settings.raw_samples)
                except CaptureError as error:
                    raise StreamError(f"Raw {channel.upper()} frame rejected: {error}") from error
            if len(text) > 65536:
                raise StreamError("Oversized raw ADC response")
        raise StreamError(f"Raw {channel.upper()} capture timed out; check adc-raw firmware/device")

    def _raw_stream(self, port):
        start = time.monotonic()
        self._emit("status", "Raw ADC — acquiring I/U buffers…")
        while not self.stop_event.is_set():
            current = self._capture_channel(port, "i")
            voltage = self._capture_channel(port, "u")
            self._emit("raw", analyze_raw_capture(time.monotonic() - start, current, voltage))

    def _serial(self):
        if self.serial_factory is None:
            import serial
            factory = serial.Serial
        else:
            factory = self.serial_factory
        options = dict(port=self.settings.port, baudrate=self.settings.baud,
                       timeout=0.1, write_timeout=1.0)
        if os.name == "posix":
            options["exclusive"] = True
        port = factory(**options)
        try:
            self._emit("status", "Synchronizing console…")
            self._command(port, "")
            self._command(port, "meas-log 0")
            self._wait_for_quiet(port)
            self._set_mux(port)
            self._confirmed_command(port, f"amplitude {self.settings.amplitude_code}", "WGEN",
                                    f"Amplitude code: {self.settings.amplitude_code}")
            self._command(port, f"range {self.settings.gain_range}")
            self._command(port, f"freq {self.settings.frequency}")
            if self.settings.source == RAW_SOURCE:
                self._raw_stream(port)
                return
            # No logging is active until the measurement task applies this last command.
            response = self._command(port, f"meas-log {LOG_COUNT}")
            decoder = LineDecoder()
            start = time.monotonic()
            last_sample = start
            self._emit("status", "Streaming — waiting for first measurement…")
            # Preserve a measurement arriving in the same read as the command prompt.
            pending = response.encode("ascii", errors="replace")
            while not self.stop_event.is_set():
                data = pending or self._read(port)
                pending = b""
                for line in decoder.feed(data):
                    if "command ignored" in line:
                        raise StreamError("Device ignored a setting command; finish calibration and retry")
                    try:
                        measurement = parse_measurement(line, time.monotonic() - start)
                    except ValueError as error:
                        self._emit("rejected", str(error))
                        continue
                    if measurement is not None:
                        last_sample = time.monotonic()
                        self._emit("measurement", measurement)
                    elif "[" in line:
                        self._emit("console", line)
                if time.monotonic() - last_sample > self.NO_DATA_SECONDS:
                    raise StreamError("No valid measurements for 8 s; check meas-log firmware and device")
        finally:
            try:
                # Always request logging to stop, including after cancellation/failure.
                port.write(b"meas-log 0\r")
            finally:
                port.close()

    def _demo(self):
        """Exercise the same console parser with an explicitly simulated series RC."""
        self._emit("status", f"DEMO — simulated {self.settings.demo_fixture}")
        rng = np.random.default_rng(37)
        start = time.monotonic()
        omega = 2 * math.pi * self.settings.frequency
        impedance = 1000 - 1j / (omega * 100e-9)
        z_short = 0.8 + 1j * omega * 20e-6
        y_open = 1 / 3.2e6 + 1j * omega * 100e-12
        # Symmetric open/short error model, inverse of the GUI's Z correction.
        measured = (impedance + z_short) / (1 + impedance * y_open)
        if self.settings.demo_fixture == "Short":
            measured = z_short
        elif self.settings.demo_fixture == "Open":
            measured = 1 / y_open
        while not self.stop_event.is_set():
            common_phase = rng.normal(0, 0.002)
            current = 80000 * np.exp(1j * common_phase) * (1 + rng.normal(0, 0.0005))
            voltage = current * measured / 1600
            if self.settings.demo_fixture == "Open":
                voltage = current
                current = voltage * 1600 / measured
            voltage *= np.exp(1j * rng.normal(0, 0.0008)) * (1 + rng.normal(0, 0.0006))
            scale = self.settings.amplitude_code / DEFAULT_AMPLITUDE_CODE
            current *= scale
            voltage *= scale
            if self.settings.source == RAW_SOURCE:
                gain_i, gain_u = RANGE_GAINS[self.settings.gain_range - 1]
                angle = 2 * np.pi * np.arange(self.settings.raw_samples) / 8
                buffers = []
                for vector, gain, offset in ((current, gain_i, 15000), (voltage, gain_u, -25000)):
                    if self.settings.mux_enabled:
                        values = 2 * gain * (vector.real * np.sin(angle) + vector.imag * np.cos(angle))
                        values += offset + rng.normal(0, 60, len(angle))
                    else:
                        values = offset + rng.normal(0, math.hypot(60, gain * 0.8), len(angle))
                    buffers.append(np.clip(np.rint(values), -(1 << 23), (1 << 23) - 1).astype(np.int32))
                self._emit("raw", analyze_raw_capture(time.monotonic() - start, *buffers))
                if self.stop_event.wait(0.5):
                    break
                continue
            if not self.settings.mux_enabled:
                vectors = []
                for gain in RANGE_GAINS[self.settings.gain_range - 1]:
                    sigma = math.hypot(60, gain * 0.8) / (gain * math.sqrt(2 * self.settings.raw_samples))
                    vectors.append(complex(*rng.normal(0, sigma, 2)))
                current, voltage = vectors
            line = (f"[MSRMT] Im I: {current.imag:.6f} Re I: {current.real:.6f} "
                    f"Im U: {voltage.imag:.6f} Re U: {voltage.real:.6f}, phi_I: 0")
            self._emit("measurement", parse_measurement(line, time.monotonic() - start))
            if self.stop_event.wait(0.5):
                break

    def run(self):
        try:
            self._emit("status", "Opening measurement session…")
            if self.settings.demo:
                self._demo()
            else:
                self._serial()
        except Cancelled:
            pass
        except queue.Full:
            # Make room to report the failure; never silently drop streaming data.
            self.events.get_nowait()
            self.events.put_nowait(("error", "UI queue overflow; acquisition stopped"))
        except (OSError, ValueError, StreamError) as error:
            if self.events.full():
                self.events.get_nowait()
            self.events.put_nowait(("error", str(error)))
        finally:
            # End marker must fit even when the GUI has temporarily stopped polling.
            if self.events.full():
                self.events.get_nowait()
            self.events.put_nowait(("done", None))
