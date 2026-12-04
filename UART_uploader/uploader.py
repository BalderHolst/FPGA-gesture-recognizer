#!/usr/bin/env python3
"""Upload the held-out CSV recordings to the Vitis CNN over a serial UART.

The board protocol is line-oriented:
  infer-upload 350
  ACC_X ACC_Y GYRO_Y
  ... (350 sample lines)

Samples are raw sensor values. This script applies the same most-active-window
selection and first-sample padding as CNN_vitis/tb_cnn_vitis.cpp; the board
performs the model's normalization. Install pyserial with `python -m pip install
pyserial`, then run `python UART_uploader/uploader.py --port <serial-port>`.
"""

import argparse
import csv
import math
import sys
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DATA_ROOT = ROOT / "Data_augment" / "data_split" / "test"
CLASS_NAMES = ("circle", "square", "triangle", "stroke", "idle")
CHANNEL_NAMES = ("ACC_X", "ACC_Y", "GYRO_Y")
INPUT_SAMPLES = 350


def read_recording(path: Path) -> list[list[float]]:
    samples = []
    with path.open(newline="") as recording:
        reader = csv.DictReader(recording)
        if reader.fieldnames is None:
            raise ValueError(f"{path}: missing CSV header")
        missing = [channel for channel in CHANNEL_NAMES if channel not in reader.fieldnames]
        if missing:
            raise ValueError(f"{path}: missing required columns: {', '.join(missing)}")

        for line_number, row in enumerate(reader, start=2):
            try:
                sample = [float(row[channel]) for channel in CHANNEL_NAMES]
            except (TypeError, ValueError) as error:
                raise ValueError(f"{path}:{line_number}: invalid sample values") from error
            if not all(math.isfinite(value) for value in sample):
                raise ValueError(f"{path}:{line_number}: non-finite sample value")
            samples.append(sample)

    if not samples:
        raise ValueError(f"{path}: recording has no samples")
    return samples


def prepare_input(samples: list[list[float]]) -> list[list[float]]:
    if len(samples) > INPUT_SAMPLES:
        movement = [
            sum(abs(samples[index + 1][channel] - samples[index][channel])
                for channel in range(len(CHANNEL_NAMES)))
            for index in range(len(samples) - 1)
        ]
        window_width = INPUT_SAMPLES - 1
        activity = sum(movement[:window_width])
        best_activity = activity
        start = 0
        for candidate in range(1, len(samples) - INPUT_SAMPLES + 1):
            activity += (
                movement[candidate + window_width - 1]
                - movement[candidate - 1]
            )
            if activity > best_activity:
                best_activity = activity
                start = candidate
        return samples[start:start + INPUT_SAMPLES]

    padding = INPUT_SAMPLES - len(samples)
    return [samples[0][:] for _ in range(padding)] + samples


def read_response(serial_port, expected_prefix: str, timeout: float) -> str:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        response = serial_port.readline().decode("ascii", errors="replace").strip()
        if not response:
            continue
        if response.startswith("ERROR "):
            raise RuntimeError(f"board: {response}")
        if response.startswith(expected_prefix):
            return response
    raise TimeoutError(f"timed out waiting for board response {expected_prefix!r}")


def run(port: str, baudrate: int, data_root: Path, timeout: float) -> None:
    try:
        import serial
    except ImportError as error:
        raise RuntimeError(
            "pyserial is required; install it with `python -m pip install pyserial`"
        ) from error

    if not data_root.is_dir():
        raise ValueError(f"test-data directory does not exist: {data_root}")

    confusion = [[0 for _ in CLASS_NAMES] for _ in CLASS_NAMES]
    with serial.Serial(
        port=port,
        baudrate=baudrate,
        timeout=0.25,
        write_timeout=timeout,
    ) as connection:
        connection.reset_input_buffer()
        for expected, class_name in enumerate(CLASS_NAMES):
            class_directory = data_root / class_name
            if not class_directory.is_dir():
                raise ValueError(f"missing class directory: {class_directory}")
            recordings = sorted(class_directory.glob("*.csv"))
            if not recordings:
                raise ValueError(f"no CSV test recordings in {class_directory}")

            for path in recordings:
                samples = prepare_input(read_recording(path))
                connection.write(f"infer-upload {INPUT_SAMPLES}\n".encode("ascii"))
                ready = read_response(connection, "READY ", timeout)
                ready_fields = ready.split()
                if ready_fields != ["READY", str(INPUT_SAMPLES), str(len(CHANNEL_NAMES))]:
                    raise RuntimeError(f"unexpected board readiness response: {ready}")

                payload = "".join(
                    " ".join(f"{value:.9g}" for value in sample) + "\n"
                    for sample in samples
                )
                connection.write(payload.encode("ascii"))
                connection.flush()

                read_response(connection, "OK upload-complete", timeout)
                result = read_response(connection, "RESULT ", timeout).split()
                if len(result) != 3 + len(CLASS_NAMES):
                    raise RuntimeError(f"malformed board result for {path}: {' '.join(result)}")
                try:
                    predicted = int(result[1])
                except ValueError as error:
                    raise RuntimeError(f"malformed prediction for {path}: {' '.join(result)}") from error
                if not 0 <= predicted < len(CLASS_NAMES):
                    raise RuntimeError(f"invalid prediction for {path}: {predicted}")
                if result[2] != CLASS_NAMES[predicted]:
                    raise RuntimeError(f"class index/name mismatch in board response: {' '.join(result)}")

                confusion[expected][predicted] += 1
                print(f"{path.name}: expected={class_name} predicted={CLASS_NAMES[predicted]}")

    total = sum(sum(row) for row in confusion)
    correct = sum(confusion[index][index] for index in range(len(CLASS_NAMES)))
    accuracy = 100.0 * correct / total if total else 0.0
    print(f"\nAccuracy: {correct}/{total} ({accuracy:.2f}%)")
    print("Confusion matrix (rows=true, columns=predicted):")
    print("true\\pred " + " ".join(f"{name:>9}" for name in CLASS_NAMES))
    for class_name, row in zip(CLASS_NAMES, confusion):
        print(f"{class_name:>9} " + " ".join(f"{value:9d}" for value in row))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="serial device, e.g. /dev/ttyUSB0")
    parser.add_argument("--baudrate", type=int, default=115200)
    parser.add_argument("--data-root", type=Path, default=DEFAULT_DATA_ROOT)
    parser.add_argument("--timeout", type=float, default=30.0,
                        help="seconds to wait for each board response")
    args = parser.parse_args()

    try:
        run(args.port, args.baudrate, args.data_root, args.timeout)
    except (OSError, RuntimeError, TimeoutError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
