#!/usr/bin/env python3
"""Evaluate all Vitis CNN filter variants over a serial UART.

The board protocol is line-oriented:
  CNN RAW
  CNN FIR
  CNN IIR
  infer-upload 350
  ACC_X ACC_Y GYRO_Y
  ... (350 sample lines)

Samples come from the exact post-filter, pre-normalization test tensors exported
by train_CNN/train_CNNs.ipynb; the board performs normalization. Install
pyserial with `python -m pip install pyserial`, then run
`python UART_uploader/uploader.py --port <serial-port>`.
"""

import argparse
import csv
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DATA_ROOT = ROOT / "train_CNN" / "test_signals"
CLASS_NAMES = ("circle", "square", "triangle", "stroke", "idle")
CHANNEL_NAMES = ("ACC_X", "ACC_Y", "GYRO_Y")
INPUT_SAMPLES = 350
NETWORK_NAMES = ("RAW", "FIR", "IIR")
DEFAULT_RESULTS_PATH = Path(__file__).resolve().parent / "results.csv"
DEFAULT_REPORT_PATH = Path(__file__).resolve().parent / "confusion_matrices.txt"


def format_sample(value: np.float32, network: str) -> str:
    if network == "RAW":
        return f"{value:.9g}"
    return str(int(value))


def load_test_signals(
    data_root: Path,
    network: str,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    path = data_root / network.lower() / "test_signals.npz"
    if not path.is_file():
        raise ValueError(
            f"missing exported {network} test signals: {path}; "
            "run the training notebook export cell first"
        )

    with np.load(path, allow_pickle=False) as exported:
        required = {"samples", "labels", "filenames"}
        missing = required - set(exported.files)
        if missing:
            raise ValueError(
                f"{path} is missing arrays: {', '.join(sorted(missing))}"
            )
        samples = exported["samples"].astype(np.float32, copy=True)
        labels = exported["labels"].astype(np.int32, copy=True)
        filenames = exported["filenames"].astype(str, copy=True)

    expected_shape = (len(labels), INPUT_SAMPLES, len(CHANNEL_NAMES))
    if samples.shape != expected_shape:
        raise ValueError(
            f"{path}: samples have shape {samples.shape}, expected {expected_shape}"
        )
    if filenames.shape != labels.shape:
        raise ValueError(
            f"{path}: labels and filenames have different lengths "
            f"({len(labels)} != {len(filenames)})"
        )
    if np.any(labels < 0) or np.any(labels >= len(CLASS_NAMES)):
        raise ValueError(f"{path}: labels contain invalid class indexes")
    if not np.isfinite(samples).all():
        raise ValueError(f"{path}: samples contain non-finite values")
    return samples, labels, filenames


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


def run(
    port: str,
    baudrate: int,
    data_root: Path,
    timeout: float,
    results_path: Path,
    report_path: Path,
) -> None:
    try:
        import serial
    except ImportError as error:
        raise RuntimeError(
            "pyserial is required; install it with `python -m pip install pyserial`"
        ) from error

    if not data_root.is_dir():
        raise ValueError(f"HLS export directory does not exist: {data_root}")

    confusion_by_network = {
        network: [[0 for _ in CLASS_NAMES] for _ in CLASS_NAMES]
        for network in NETWORK_NAMES
    }
    results_path.parent.mkdir(parents=True, exist_ok=True)
    fieldnames = [
        "network",
        "recording",
        "expected_index",
        "expected_class",
        "predicted_index",
        "predicted_class",
        *(f"logit_{class_name}" for class_name in CLASS_NAMES),
    ]
    with (
        serial.Serial(
            port=port,
            baudrate=baudrate,
            timeout=0.25,
            write_timeout=timeout,
        ) as connection,
        results_path.open("w", newline="", encoding="utf-8") as results_file,
    ):
        writer = csv.DictWriter(results_file, fieldnames=fieldnames)
        writer.writeheader()
        connection.reset_input_buffer()
        for network in NETWORK_NAMES:
            print(f"\n=== CNN {network} ===")
            connection.write(f"CNN {network}\n".encode("ascii"))
            response = read_response(connection, f"OK CNN {network}", timeout)
            if response != f"OK CNN {network}":
                raise RuntimeError(f"unexpected network switch response: {response}")

            confusion = confusion_by_network[network]
            samples, labels, filenames = load_test_signals(
                data_root, network
            )
            for expected, recording_name, recording in zip(
                labels, filenames, samples
            ):
                connection.write(
                    f"infer-upload {INPUT_SAMPLES}\n".encode("ascii")
                )
                ready = read_response(connection, "READY ", timeout)
                ready_fields = ready.split()
                if ready_fields != [
                    "READY",
                    str(INPUT_SAMPLES),
                    str(len(CHANNEL_NAMES)),
                ]:
                    raise RuntimeError(
                        f"unexpected board readiness response: {ready}"
                    )

                payload = "".join(
                    " ".join(format_sample(value, network) for value in sample)
                    + "\n"
                    for sample in recording
                )
                connection.write(payload.encode("ascii"))
                connection.flush()

                read_response(connection, "OK upload-complete", timeout)
                result = read_response(connection, "RESULT ", timeout).split()
                if len(result) != 3 + len(CLASS_NAMES):
                    raise RuntimeError(
                        f"malformed board result for {recording_name}: "
                        f"{' '.join(result)}"
                    )
                try:
                    predicted = int(result[1])
                except ValueError as error:
                    raise RuntimeError(
                        f"malformed prediction for {recording_name}: "
                        f"{' '.join(result)}"
                    ) from error
                if not 0 <= predicted < len(CLASS_NAMES):
                    raise RuntimeError(
                        f"invalid prediction for {recording_name}: {predicted}"
                    )
                if result[2] != CLASS_NAMES[predicted]:
                    raise RuntimeError(
                        "class index/name mismatch in board response: "
                        f"{' '.join(result)}"
                    )

                expected_index = int(expected)
                confusion[expected_index][predicted] += 1
                writer.writerow({
                    "network": network,
                    "recording": recording_name,
                    "expected_index": expected_index,
                    "expected_class": CLASS_NAMES[expected_index],
                    "predicted_index": predicted,
                    "predicted_class": CLASS_NAMES[predicted],
                    **{
                        f"logit_{class_name}": result[index + 3]
                        for index, class_name in enumerate(CLASS_NAMES)
                    },
                })
                results_file.flush()
                print(
                    f"{recording_name}: expected={CLASS_NAMES[expected_index]} "
                    f"predicted={CLASS_NAMES[predicted]}"
                )

    report_lines = []
    for network, confusion in confusion_by_network.items():
        total = sum(sum(row) for row in confusion)
        correct = sum(
            confusion[index][index] for index in range(len(CLASS_NAMES))
        )
        accuracy = 100.0 * correct / total if total else 0.0
        report_lines.extend([
            f"CNN {network}",
            f"Accuracy: {correct}/{total} ({accuracy:.2f}%)",
            "Confusion matrix (rows=true, columns=predicted):",
            "true\\pred " + " ".join(f"{name:>9}" for name in CLASS_NAMES),
        ])
        report_lines.extend(
            f"{class_name:>9} "
            + " ".join(f"{value:9d}" for value in row)
            for class_name, row in zip(CLASS_NAMES, confusion)
        )
        report_lines.append("")

    report = "\n".join(report_lines)
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(report + "\n", encoding="utf-8")
    print(f"\n{report}")
    print(f"Results saved to {results_path}")
    print(f"Confusion matrices saved to {report_path}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="serial device, e.g. /dev/ttyUSB0")
    parser.add_argument("--baudrate", type=int, default=115200)
    parser.add_argument(
        "--data-root",
        type=Path,
        default=DEFAULT_DATA_ROOT,
        help="test_signals root containing raw/, fir/, and iir/ exports",
    )
    parser.add_argument("--timeout", type=float, default=30.0,
                        help="seconds to wait for each board response")
    parser.add_argument(
        "--results",
        type=Path,
        default=DEFAULT_RESULTS_PATH,
        help="output CSV path for per-recording results",
    )
    parser.add_argument(
        "--report",
        type=Path,
        default=DEFAULT_REPORT_PATH,
        help="output text path for accuracies and confusion matrices",
    )
    args = parser.parse_args()

    try:
        run(
            args.port,
            args.baudrate,
            args.data_root,
            args.timeout,
            args.results,
            args.report,
        )
    except (OSError, RuntimeError, TimeoutError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
