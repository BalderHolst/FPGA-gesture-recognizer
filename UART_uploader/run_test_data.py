#!/usr/bin/env python3
"""Evaluate CNN and SNN filter variants over a serial UART.

The board uses line-oriented commands and a binary sample payload:
  CNN|SNN RAW|FIR|IIR
  infer-upload <sample-count>
  READY <sample-count> <channel-count> f32le
  ... little-endian IEEE-754 float32 sample bytes
  <model> <filter> <class index> <class name> <five scores> seq=<n> time_ms=<n>

The scores are "-" for the SNN, because they cannot be read from the hardware.
They are left empty in the results file.

The samples are the post-filter, pre-normalization test windows exported by
train_CNN/train_CNNs.ipynb and train_SNN/train_SNNs.ipynb. Both networks use
the same six-channel windows; the board normalizes them.

Examples:
  python UART_uploader/run_test_data.py --port /dev/ttyUSB0
  python UART_uploader/run_test_data.py --port /dev/ttyUSB0 -n 5
  python UART_uploader/run_test_data.py --port /dev/ttyUSB0 \
      --combos CNN:RAW SNN:FIR SNN:IIR
"""

import argparse
import csv
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DATA_ROOT = ROOT / "train_CNN" / "test_signals"
DEFAULT_SNN_DATA_ROOT = ROOT / "train_SNN" / "test_signals"
CLASS_NAMES = ("circle", "square", "triangle", "stroke", "idle")
CHANNEL_NAMES = ("ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z")
INPUT_SAMPLES = 208
FILTER_NAMES = ("RAW", "FIR", "IIR")
NETWORK_NAMES = ("CNN", "SNN")
DEFAULT_RESULTS_PATH = Path(__file__).resolve().parent / "results.csv"
DEFAULT_REPORT_PATH = Path(__file__).resolve().parent / "confusion_matrices.txt"

Config = tuple[str, str]


def positive_int(value: str) -> int:
    parsed = int(value)
    if parsed < 1:
        raise argparse.ArgumentTypeError("value must be at least 1")
    return parsed


def limit_samples_per_class(
    samples: np.ndarray,
    labels: np.ndarray,
    filenames: np.ndarray,
    limit: int | None,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    if limit is None:
        return samples, labels, filenames

    class_counts = np.zeros(len(CLASS_NAMES), dtype=np.int32)
    selected_indices = []
    for index, label in enumerate(labels):
        if class_counts[label] < limit:
            selected_indices.append(index)
            class_counts[label] += 1
    return (
        samples[selected_indices],
        labels[selected_indices],
        filenames[selected_indices],
    )


def load_test_signals(
    data_root: Path,
    network_filter: str,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    path = data_root / network_filter.lower() / "test_signals.npz"
    if not path.is_file():
        raise ValueError(
            f"missing exported {network_filter} test signals: {path}; "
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

    expected_shape = (
        len(labels),
        INPUT_SAMPLES,
        len(CHANNEL_NAMES),
    )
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
            details = []
            if "prediction/score mismatch" in response:
                for _ in range(2):
                    score_line = (
                        serial_port.readline()
                        .decode("ascii", errors="replace")
                        .strip()
                    )
                    if score_line:
                        details.append(score_line)
            suffix = f"\n{chr(10).join(details)}" if details else ""
            raise RuntimeError(f"board: {response}{suffix}")
        if response.startswith(expected_prefix):
            return response
    raise TimeoutError(f"timed out waiting for board response {expected_prefix!r}")


def send_line(serial_port, line: str) -> None:
    serial_port.write(f"{line}\r".encode("ascii"))
    serial_port.flush()


def request_upload(
    serial_port,
    input_samples: int,
    input_channels: int,
    timeout: float,
) -> None:
    command = f"infer-upload {input_samples}"
    for attempt in range(2):
        send_line(serial_port, command)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            response = (
                serial_port.readline()
                .decode("ascii", errors="replace")
                .strip()
            )
            if not response:
                continue
            if response.startswith("READY "):
                ready_fields = response.split()
                if ready_fields != [
                    "READY",
                    str(input_samples),
                    str(input_channels),
                    "f32le",
                ]:
                    raise RuntimeError(
                        f"unexpected board readiness response: {response}"
                    )
                return
            if response.startswith("ERROR ") and attempt == 0:
                break
            if response.startswith("ERROR "):
                raise RuntimeError(f"board: {response}")
        else:
            raise TimeoutError(
                f"timed out waiting for upload readiness after {command!r}"
            )
    raise RuntimeError(f"board rejected upload header {command!r} twice")


def run(
    port: str,
    baudrate: int,
    data_root: Path,
    snn_data_root: Path,
    configs: list[Config],
    timeout: float,
    results_path: Path,
    report_path: Path,
    samples_per_class: int | None,
) -> None:
    try:
        import serial
    except ImportError as error:
        raise RuntimeError(
            "pyserial is required; install it with `python -m pip install pyserial`"
        ) from error

    confusion_by_network = {
        config: [[0 for _ in CLASS_NAMES] for _ in CLASS_NAMES]
        for config in configs
    }
    results_path.parent.mkdir(parents=True, exist_ok=True)
    fieldnames = [
        "network",
        "filter",
        "recording",
        "expected_index",
        "expected_class",
        "predicted_index",
        "predicted_class",
        *(f"logit_{class_name}" for class_name in CLASS_NAMES),
        "sequence",
        "time_ms",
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
        for network, network_filter in configs:
            samples, labels, filenames = load_test_signals(
                data_root if network == "CNN" else snn_data_root,
                network_filter,
            )
            samples, labels, filenames = limit_samples_per_class(
                samples,
                labels,
                filenames,
                samples_per_class,
            )
            if samples_per_class is not None:
                print(
                    f"Uploading at most {samples_per_class} samples per class "
                    f"({len(samples)} total)"
                )

            command = f"{network} {network_filter}"
            print(f"\n=== {command} ===")
            send_line(connection, command)
            response = read_response(connection, f"OK {command}", timeout)
            if response != f"OK {command}":
                raise RuntimeError(f"unexpected network switch response: {response}")

            confusion = confusion_by_network[(network, network_filter)]
            for expected, recording_name, recording in zip(
                labels, filenames, samples
            ):
                request_upload(
                    connection,
                    INPUT_SAMPLES,
                    len(CHANNEL_NAMES),
                    timeout,
                )

                payload = np.asarray(
                    recording,
                    dtype="<f4",
                    order="C",
                ).tobytes(
                    order="C",
                )
                expected_bytes = INPUT_SAMPLES * len(CHANNEL_NAMES) * 4
                if len(payload) != expected_bytes:
                    raise RuntimeError(
                        f"{command}: encoded {len(payload)} bytes, "
                        f"expected {expected_bytes}"
                    )
                connection.write(payload)
                connection.flush()

                read_response(connection, "OK upload-complete", timeout)
                result = read_response(connection, f"{network} {network_filter} ", timeout).split()
                if (
                    len(result) != 6 + len(CLASS_NAMES)
                    or not result[-2].startswith("seq=")
                    or not result[-1].startswith("time_ms=")
                ):
                    raise RuntimeError(
                        f"malformed board result for {recording_name}: "
                        f"{' '.join(result)}"
                    )
                try:
                    predicted = int(result[2])
                except ValueError as error:
                    raise RuntimeError(
                        f"malformed prediction for {recording_name}: "
                        f"{' '.join(result)}"
                    ) from error
                if not 0 <= predicted < len(CLASS_NAMES):
                    raise RuntimeError(
                        f"invalid prediction for {recording_name}: {predicted}"
                    )
                if result[3] != CLASS_NAMES[predicted]:
                    raise RuntimeError(
                        "class index/name mismatch in board response: "
                        f"{' '.join(result)}"
                    )

                expected_index = int(expected)
                confusion[expected_index][predicted] += 1
                writer.writerow({
                    "network": network,
                    "filter": network_filter,
                    "recording": recording_name,
                    "expected_index": expected_index,
                    "expected_class": CLASS_NAMES[expected_index],
                    "predicted_index": predicted,
                    "predicted_class": CLASS_NAMES[predicted],
                    **{
                        f"logit_{class_name}": "" if result[index + 4] == "-" else result[index + 4]
                        for index, class_name in enumerate(CLASS_NAMES)
                    },
                    "sequence": result[-2].removeprefix("seq="),
                    "time_ms": result[-1].removeprefix("time_ms="),
                })
                results_file.flush()
                print(
                    f"{recording_name}: expected={CLASS_NAMES[expected_index]} "
                    f"predicted={CLASS_NAMES[predicted]}"
                )

    report_lines = []
    for (network, network_filter), confusion in confusion_by_network.items():
        total = sum(sum(row) for row in confusion)
        correct = sum(
            confusion[index][index] for index in range(len(CLASS_NAMES))
        )
        accuracy = 100.0 * correct / total if total else 0.0
        report_lines.extend([
            f"{network} {network_filter}",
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


def parse_configs(
    networks: list[str],
    network_filters: list[str],
    combos: list[str] | None,
) -> list[Config]:
    if combos is not None:
        configs: list[Config] = []
        for combo in combos:
            parts = combo.upper().split(":")
            if (
                len(parts) != 2
                or parts[0] not in NETWORK_NAMES
                or parts[1] not in FILTER_NAMES
            ):
                raise ValueError(
                    f"invalid --combos value {combo!r}; "
                    "expected NETWORK:FILTER, e.g. SNN:RAW"
                )
            config = (parts[0], parts[1])
            if config not in configs:
                configs.append(config)
        return configs
    return [
        (network, network_filter)
        for network in networks
        for network_filter in network_filters
    ]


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
    parser.add_argument(
        "--snn-data-root",
        type=Path,
        default=DEFAULT_SNN_DATA_ROOT,
        help="SNN test_signals root containing raw/, fir/, and iir/ exports",
    )
    parser.add_argument(
        "--networks",
        nargs="+",
        choices=[name.lower() for name in NETWORK_NAMES],
        type=str.lower,
        default=[name.lower() for name in NETWORK_NAMES],
        help="network types to test (default: cnn snn)",
    )
    parser.add_argument(
        "--filters",
        nargs="+",
        choices=[name.lower() for name in FILTER_NAMES],
        type=str.lower,
        default=["raw", "fir", "iir"],
        help="filter variants to test (default: raw fir iir)",
    )
    parser.add_argument(
        "--combos",
        nargs="+",
        metavar="NETWORK:FILTER",
        help="exact combinations, overriding --networks and --filters",
    )
    parser.add_argument(
        "-n",
        type=positive_int,
        metavar="N",
        help="maximum samples to upload for each class (default: all)",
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
        configs = parse_configs(
            [network.upper() for network in args.networks],
            [network_filter.upper() for network_filter in args.filters],
            args.combos,
        )
        run(
            args.port,
            args.baudrate,
            args.data_root,
            args.snn_data_root,
            configs,
            args.timeout,
            args.results,
            args.report,
            args.n,
        )
    except (OSError, RuntimeError, TimeoutError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
