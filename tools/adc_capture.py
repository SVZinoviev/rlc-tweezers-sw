#!/usr/bin/env python3
"""Capture the adc-raw console protocol, save samples, and compare U with I."""

import argparse
import csv
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import sys
import time

import numpy as np


ADC_MIN = -(1 << 23)
ADC_MAX = (1 << 23) - 1
MAX_SAMPLES = 1024


class CaptureError(RuntimeError):
    pass


def read_until(port, predicate, timeout, transcript):
    deadline = time.monotonic() + timeout
    text = ""
    while time.monotonic() < deadline:
        data = port.read(max(1, min(port.in_waiting, 4096)))
        if data:
            decoded = data.decode("ascii", errors="replace").replace("\x00", "")
            transcript.append(decoded)
            text += decoded
            if predicate(text):
                return text
    raise CaptureError(f"Console response timed out after {timeout:g}s. Last output: {text[-300:]!r}")


def send_command(port, command, timeout, transcript):
    port.write((command + "\r").encode("ascii"))
    port.flush()
    text = read_until(
        port, lambda response: command in response and ">" in response.split(command, 1)[1],
        timeout, transcript,
    )
    if "Usage:" in text or "Invalid value" in text:
        raise CaptureError(f"Console rejected {command!r}: {text!r}")


def parse_capture(text, channel, count):
    """Validate framing, sample indices, count, and signed 24-bit values."""
    header = re.search(r"ADC_RAW_BEGIN channel=([iu]) count=(\d+)", text)
    if header is None:
        raise CaptureError("No ADC_RAW_BEGIN received; flash firmware supporting adc-raw.")
    if header.group(1) != channel or int(header.group(2)) != count:
        raise CaptureError("ADC capture channel/count differs from the request.")
    body = text[header.end():]
    if "ADC_RAW_END" not in body:
        raise CaptureError("Incomplete ADC frame: ADC_RAW_END is missing.")
    body = body.split("ADC_RAW_END", 1)[0]
    samples = []
    for line in re.split(r"[\r\n]+", body):
        line = line.strip().lstrip(">").strip()
        if not line or line == "index,raw":
            continue
        row = re.fullmatch(r"(\d+),(-?\d+)", line)
        if row is None:
            raise CaptureError(f"Malformed/interleaved ADC row: {line!r}")
        index, value = map(int, row.groups())
        if index != len(samples):
            raise CaptureError(f"ADC sample index {index}; expected {len(samples)}.")
        if not ADC_MIN <= value <= ADC_MAX:
            raise CaptureError(f"ADC sample {index} is outside the signed 24-bit range: {value}.")
        samples.append(value)
    if len(samples) != count:
        raise CaptureError(f"Received {len(samples)} ADC samples; expected {count}.")
    return np.asarray(samples, dtype=np.int32)


def capture_channel(port, channel, count, timeout, transcript):
    command = f"adc-raw {channel} {count}"
    port.write((command + "\r").encode("ascii"))
    port.flush()
    text = read_until(
        port,
        lambda response: "ADC_RAW_END" in response or "Usage: adc-raw" in response
        or "Capture failed" in response or "Invalid sample count" in response,
        timeout, transcript,
    )
    return parse_capture(text, channel, count)


def sine_fit(samples, frequency):
    n = np.arange(len(samples), dtype=float)
    phase = 2 * np.pi * frequency * n
    design = np.column_stack((np.sin(phase), np.cos(phase), np.ones(len(n))))
    coefficients = np.linalg.lstsq(design, samples, rcond=None)[0]
    fitted = design @ coefficients
    residual = samples - fitted
    energy = float(np.sum((samples - np.mean(samples)) ** 2))
    r_squared = 1 - float(residual @ residual) / energy if energy > 0 else 0.0
    return {
        "sine_amplitude_codes": float(np.hypot(*coefficients[:2])),
        "sine_offset_codes": float(coefficients[2]),
        "sine_r_squared": max(0.0, r_squared),
        "residual_rms_codes": float(np.sqrt(np.mean(residual ** 2))),
        "frequency_cycles_per_sample": float(frequency),
    }, fitted


def dominant_frequency(samples):
    """Find the U tone without assuming that the nominal ADC rate is exact."""
    centered = samples - np.mean(samples)
    if not np.any(centered):
        return 0.125
    nfft = max(4096, len(samples) * 16)
    spectrum = np.abs(np.fft.rfft(centered, n=nfft))
    # At least two cycles are needed to assess a sine reliably.
    first = max(1, int(np.ceil(2 * nfft / len(samples))))
    peak = first + int(np.argmax(spectrum[first:-1]))
    low = max(2 / len(samples), (peak - 2) / nfft)
    high = min(0.5 - 1 / nfft, (peak + 2) / nfft)
    # Refine the FFT estimate by maximizing the least-squares sine fit.
    for _ in range(35):
        a = low + (high - low) / 3
        b = high - (high - low) / 3
        if sine_fit(samples, a)[0]["sine_r_squared"] < sine_fit(samples, b)[0]["sine_r_squared"]:
            low = a
        else:
            high = b
    return (low + high) / 2


def analyze(channels, min_u_r2=0.9, max_leakage=0.1, min_u_amplitude=1000):
    frequency = dominant_frequency(channels["u"].astype(float))
    stats, fits = {}, {}
    for channel, samples in channels.items():
        values = samples.astype(float)
        metrics, fits[channel] = sine_fit(values, frequency)
        centered = values - np.mean(values)
        metrics.update({
            "count": len(values),
            "min_codes": int(np.min(values)),
            "max_codes": int(np.max(values)),
            "mean_codes": float(np.mean(values)),
            "ac_rms_codes": float(np.sqrt(np.mean(centered ** 2))),
            "peak_to_peak_codes": int(np.max(values) - np.min(values)),
            "near_rail_samples": int(np.count_nonzero(np.abs(values) >= ADC_MAX * 0.995)),
        })
        stats[channel] = metrics
    amplitude_u = stats["u"]["sine_amplitude_codes"]
    rms_u = stats["u"]["ac_rms_codes"]
    ratio = stats["i"]["sine_amplitude_codes"] / amplitude_u if amplitude_u > 0 else None
    rms_ratio = stats["i"]["ac_rms_codes"] / rms_u if rms_u > 0 else None
    checks = {
        "u_has_visible_signal": amplitude_u >= min_u_amplitude,
        "u_is_sinusoidal": stats["u"]["sine_r_squared"] >= min_u_r2,
        "i_sine_is_small": ratio is not None and ratio <= max_leakage,
        "i_total_ac_is_small": rms_ratio is not None and rms_ratio <= max_leakage,
        "no_clipping": all(s["near_rail_samples"] == 0 for s in stats.values()),
    }
    return {
        "channels": stats,
        "i_to_u_sine_amplitude_ratio": ratio,
        "i_to_u_ac_rms_ratio": rms_ratio,
        "checks": checks,
        "matches_expectation": all(checks.values()),
        "thresholds": {"min_u_r_squared": min_u_r2, "max_i_to_u_ratio": max_leakage,
                       "min_u_sine_amplitude_codes": min_u_amplitude},
    }, fits


def save_samples(path, samples):
    with path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(("index", "raw"))
        writer.writerows(enumerate(map(int, samples)))


def load_samples(path):
    with path.open(newline="") as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames != ["index", "raw"]:
            raise CaptureError(f"{path}: expected CSV columns index,raw.")
        rows = list(reader)
    frame = "ADC_RAW_BEGIN channel=u count={}\n{}\nADC_RAW_END".format(
        len(rows), "\n".join(f"{row['index']},{row['raw']}" for row in rows))
    if not 32 <= len(rows) <= MAX_SAMPLES:
        raise CaptureError(f"{path}: visualization requires 32..{MAX_SAMPLES} samples.")
    return parse_capture(frame, "u", len(rows))


def plot_capture(channels, summary, fits, path, sample_rate=None, show=False):
    import matplotlib
    if not show:
        matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, axes = plt.subplots(3, 1, figsize=(12, 9), layout="constrained")
    colors = {"u": "#1464ad", "i": "#ca6b12"}
    for channel, samples in channels.items():
        x = np.arange(len(samples), dtype=float)
        if sample_rate:
            x = x / sample_rate * 1000
        axes[0].plot(x, samples, color=colors[channel], label=channel.upper(), lw=1)
        ax = axes[1 if channel == "u" else 2]
        ax.plot(x, samples, ".-", color=colors[channel], ms=2, lw=0.8, label="Raw ADC")
        ax.plot(x, fits[channel], color="#282828", lw=1, alpha=0.8, label="Sine fit at U tone")
        stats = summary["channels"][channel]
        ax.set_title(f"{channel.upper()} (own scale): amplitude {stats['sine_amplitude_codes']:,.1f} codes; "
                     f"fit R²={stats['sine_r_squared']:.4f}; AC RMS={stats['ac_rms_codes']:,.1f}")
        ax.legend(loc="upper right")
    axes[0].set_title("U and I on the same ADC scale")
    axes[0].legend(loc="upper right")
    for ax in axes:
        ax.set_xlabel("Time (ms; supplied sample rate)" if sample_rate else "Sample index")
        ax.set_ylabel("Signed ADC codes")
        ax.grid(alpha=0.25)
    ratio = summary["i_to_u_sine_amplitude_ratio"]
    ratio_text = f"{ratio:.6%}" if ratio is not None else "undefined"
    state = "MATCH" if summary["matches_expectation"] else "CHECK SIGNALS"
    fig.suptitle(f"ADC capture — {state} — I/U sine amplitude: {ratio_text}\n"
                 f"U tone: {summary['channels']['u']['frequency_cycles_per_sample']:.6f} cycles/sample")
    fig.savefig(path, dpi=160)
    if show:
        plt.show()
    plt.close(fig)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--samples", type=int, default=512, help="Samples per channel (32..1024)")
    parser.add_argument("--timeout", type=float, default=30, help="Seconds per command/capture")
    parser.add_argument("--frequency", type=int, choices=(100, 1000, 10000), help="Optionally set excitation frequency")
    parser.add_argument("--range", dest="gain_range", type=int, choices=range(1, 8), help="Optionally set gain range; 4 gives both channels unity gain")
    parser.add_argument("--sample-rate", type=float, help="Known actual ADC rate in samples/s, for time axis")
    parser.add_argument("--output", type=Path, help="New capture directory (must not already exist)")
    parser.add_argument("--input", type=Path, help="Replot saved u.csv and i.csv without serial access")
    parser.add_argument("--min-u-r2", type=float, default=0.9)
    parser.add_argument("--max-leakage", type=float, default=0.1, help="Maximum I/U sine and AC RMS ratios (default 0.1)")
    parser.add_argument("--min-u-amplitude", type=float, default=1000, help="Minimum U sine amplitude, ADC codes")
    parser.add_argument("--show", action="store_true", help="Also open an interactive plot window")
    parser.add_argument("--check", action="store_true", help="Return exit status 2 if signal expectations fail")
    args = parser.parse_args(argv)
    if not 32 <= args.samples <= MAX_SAMPLES:
        parser.error("--samples must be between 32 and 1024")
    if (not np.isfinite(args.timeout) or args.timeout <= 0 or not 0 <= args.min_u_r2 <= 1
            or not np.isfinite(args.max_leakage) or args.max_leakage < 0
            or not np.isfinite(args.min_u_amplitude) or args.min_u_amplitude < 0
            or (args.sample_rate is not None and (not np.isfinite(args.sample_rate) or args.sample_rate <= 0))):
        parser.error("Timeout/sample rate must be positive; thresholds must be finite and in range")
    output = args.output or Path("build/adc-captures") / datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    transcript = []
    try:
        output.mkdir(parents=True, exist_ok=False)
        if args.input:
            channels = {channel: load_samples(args.input / f"{channel}.csv") for channel in ("u", "i")}
            metadata = {"source": "saved_capture", "input": str(args.input.resolve())}
        else:
            import serial
            metadata = {"source": "serial", "port": args.port, "baud": args.baud,
                        "requested_frequency_hz": args.frequency, "requested_range": args.gain_range,
                        "captured_at_utc": datetime.now(timezone.utc).isoformat()}
            # The existing gain/rate stay unchanged unless explicitly requested.
            with serial.Serial(args.port, args.baud, timeout=0.1, write_timeout=2, exclusive=True) as port:
                port.reset_input_buffer()
                port.write(b"\r")
                port.flush()
                read_until(port, lambda response: ">" in response, args.timeout, transcript)
                send_command(port, "meas-log 0", args.timeout, transcript)
                if args.gain_range is not None:
                    send_command(port, f"range {args.gain_range}", args.timeout, transcript)
                if args.frequency is not None:
                    send_command(port, f"freq {args.frequency}", args.timeout, transcript)
                channels = {}
                for channel in ("u", "i"):
                    print(f"Capturing {channel.upper()}: {args.samples} samples...", flush=True)
                    channels[channel] = capture_channel(port, channel, args.samples, args.timeout, transcript)
                    save_samples(output / f"{channel}.csv", channels[channel])
        for channel, samples in channels.items():
            save_samples(output / f"{channel}.csv", samples)
        summary, fits = analyze(channels, args.min_u_r2, args.max_leakage, args.min_u_amplitude)
        summary["capture"] = metadata
        summary["supplied_sample_rate_hz"] = args.sample_rate
        (output / "summary.json").write_text(json.dumps(summary, indent=2, allow_nan=False) + "\n")
        plot_capture(channels, summary, fits, output / "adc.png", args.sample_rate, args.show)
        print("MATCH: U sine with small I leakage" if summary["matches_expectation"] else "CHECK SIGNALS: expected U sine / small I leakage not confirmed")
        for channel, stats in summary["channels"].items():
            print(f"{channel.upper()}: sine amplitude={stats['sine_amplitude_codes']:,.2f} codes; "
                  f"AC RMS={stats['ac_rms_codes']:,.2f}; R²={stats['sine_r_squared']:.5f}; "
                  f"near-rail samples={stats['near_rail_samples']}")
        ratio = summary["i_to_u_sine_amplitude_ratio"]
        print(f"I/U sine amplitude: {ratio:.6%}" if ratio is not None else "I/U sine amplitude: undefined")
        print(f"Checks: {summary['checks']}\nResults: {output.resolve()}")
        return 2 if args.check and not summary["matches_expectation"] else 0
    except (CaptureError, OSError, ValueError, ImportError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1
    finally:
        if output.is_dir() and transcript:
            (output / "console.txt").write_text("".join(transcript))


if __name__ == "__main__":
    sys.exit(main())
