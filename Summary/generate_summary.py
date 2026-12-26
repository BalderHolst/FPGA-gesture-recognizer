#!/usr/bin/env python3
"""Generate the report-data JSON from the checked-in repository artifacts."""

from __future__ import annotations

import csv
import json
import re
import subprocess
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
from scipy import signal


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = Path(__file__).with_name("summary.json")
CLASSES = ("circle", "square", "triangle", "stroke", "idle")
VARIANTS = ("raw", "fir", "iir")
FS_HZ = 104.0
CUTOFF_HZ = 8.0
FIR_TAPS = 31
IIR_ORDER = 2
EXTERNAL_VITIS_ROOT = Path("/home/balder/Documents/assign3_vitis")
EXTERNAL_VIVADO_ROOT = Path("/home/balder/Documents/assign3_vivado")  # IMU-only block_RAM project
DFX_VIVADO_ROOT = Path("/vivado/assign3_vivado")  # full design with DFX configurations
ORIGINAL_NAMES = {path.name for path in (ROOT / "IMU_recorder/recordings").glob("*/*.csv")}
BOARD_RESULTS = ROOT / "UART_uploader/results_208.csv"
LIVE_RING_SAMPLES = 208
DFX_RUNS = (
    ("impl_1", "CNN_RAW", "NONE"),
    ("child_0_impl_1", "CNN_FIR", "FIR"),
    ("child_1_impl_1", "CNN_IIR", "IIR"),
    ("child_2_impl_1", "SNN_RAW", "NONE"),
    ("child_3_impl_1", "SNN_FIR", "FIR"),
    ("child_4_impl_1", "SNN_IIR", "IIR"),
)


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def notebook_output(path: Path) -> str:
    notebook = read_json(path)
    chunks = []
    for cell in notebook["cells"]:
        for output in cell.get("outputs", []):
            text = output.get("text")
            if text:
                chunks.append("".join(text))
            plain = output.get("data", {}).get("text/plain")
            if plain:
                chunks.append("".join(plain))
    return "\n".join(chunks)


def confusion_metrics(matrix: list[list[int]]) -> dict:
    rows = len(matrix)
    per_class = {}
    for index, label in enumerate(CLASSES[:rows]):
        true_positive = matrix[index][index]
        false_positive = sum(matrix[row][index] for row in range(rows)) - true_positive
        false_negative = sum(matrix[index]) - true_positive
        precision = true_positive / (true_positive + false_positive) if true_positive + false_positive else 0.0
        recall = true_positive / (true_positive + false_negative) if true_positive + false_negative else 0.0
        f1 = 2.0 * precision * recall / (precision + recall) if precision + recall else 0.0
        per_class[label] = {
            "support": sum(matrix[index]),
            "precision": precision,
            "recall": recall,
            "f1": f1,
        }
    correct = sum(matrix[index][index] for index in range(rows))
    total = sum(sum(row) for row in matrix)
    return {
        "correct": correct,
        "total": total,
        "accuracy": correct / total,
        "confusion_matrix": matrix,
        "class_order": list(CLASSES[:rows]),
        "per_class": per_class,
    }


def parse_software_results() -> dict:
    cnn_text = notebook_output(ROOT / "train_CNN/train_CNNs.ipynb")
    snn_text = notebook_output(ROOT / "train_SNN/train_SNNs.ipynb")
    results = {}
    for model, text in (("cnn", cnn_text), ("snn", snn_text)):
        results[model] = {}
        pattern = re.compile(
            rf"({'|'.join(v.upper() for v in VARIANTS)}): "
            r"test loss=([0-9.]+), accuracy=([0-9.]+)%"
            r"(?:, input spikes/window=(\d+), hidden spikes/window=(\d+))?\s*\n"
            r"(\[\[.*?\]\])",
            re.DOTALL,
        )
        for match in pattern.finditer(text):
            variant = match.group(1).lower()
            matrix = [
                [int(item) for item in row.split()]
                for row in match.group(6).replace("[", "").replace("]", "").split("\n")
                if row.strip()
            ]
            if len(matrix) != 5:
                raise RuntimeError(f"Could not parse {model} {variant} confusion matrix")
            item = confusion_metrics(matrix)
            item.update({"test_loss": float(match.group(2))})
            if match.group(4):
                input_spikes = int(match.group(4))
                hidden_spikes = int(match.group(5))
                item.update(
                    {
                        "input_spikes_per_window": input_spikes,
                        "hidden_spikes_per_window": hidden_spikes,
                        "input_activity_fraction": input_spikes / (208 * 12),
                        "hidden_activity_fraction": hidden_spikes / (208 * 64),
                        "synops_per_window": input_spikes * 64 + hidden_spikes * 5,
                    }
                )
            results[model][variant] = item
    if set(results["cnn"]) != set(VARIANTS) or set(results["snn"]) != set(VARIANTS):
        raise RuntimeError("Notebook result extraction did not find all six configurations")

    for variant in VARIANTS:
        val_accuracy = read_json(ROOT / f"train_CNN/training/{variant}/history.json")["val_accuracy"]
        best_epoch = int(np.argmax(val_accuracy)) + 1
        results["cnn"][variant].update(
            {
                "best_epoch": best_epoch,
                "completed_epochs": len(val_accuracy),
            }
        )
        history = read_json(ROOT / f"train_SNN/training/{variant}/history.json")
        val_accuracy = history["val_accuracy"]
        best_epoch = int(np.argmax(val_accuracy)) + 1
        results["snn"][variant].update(
            {
                "best_epoch": best_epoch,
                "completed_epochs": len(val_accuracy),
            }
        )
        scale = {"raw": 8192, "fir": 16384, "iir": 16384}[variant]
        results["snn"][variant].update(
            {
                "fixed_point": {
                    "weight_scale": scale,
                    "accuracy": results["snn"][variant]["accuracy"],
                    "prediction_agreement": 1.0,
                    "score_agreement_claim": None,
                    "agreement_basis": "prediction agreement in the current SNN notebook; bit-exact score agreement is documented only for the older SNN_Test export",
                }
            }
        )

    return results


def parse_threshold_sweep() -> list[dict]:
    rows = read_json(ROOT / "train_SNN/threshold_sweep.json")
    return [
        {
            "threshold": row["threshold"],
            "test_accuracy": row["test_acc"],
            "input_spikes_per_window": row["input_spikes"],
            "hidden_spikes_per_window": row["hidden_spikes"],
            "synops_per_window": row["synops"],
        }
        for row in rows
    ]


def parse_legacy_snn_results() -> dict:
    source = read_json(ROOT / "SNN_Test/snn_imu_out/results.json")
    return {
        "conditions": source["conditions"],
        "threshold_sweep": source["threshold_sweep"],
        "config": source["config"],
        "provenance": "Older SNN_Test training/export artifacts, separate from the current train_SNN notebook.",
    }


def dataset_summary() -> dict:
    raw_root = ROOT / "IMU_recorder/recordings"
    raw = {}
    all_samples = 0
    all_raw_samples = 0
    all_files = 0
    all_duplicates = 0
    dates = Counter()
    for gesture in CLASSES:
        files = sorted((raw_root / gesture).glob("*.csv"))
        samples = 0
        duplicates = 0
        lengths = []
        for path in files:
            with path.open(newline="", encoding="utf-8") as stream:
                rows = list(csv.DictReader(stream))
            channels = ("ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z")
            previous = None
            sample_count = 0
            for row in rows:
                current = tuple(row[channel] for channel in channels)
                if previous != current:
                    sample_count += 1
                else:
                    duplicates += 1
                previous = current
            samples += sample_count
            all_raw_samples += len(rows)
            lengths.append(sample_count)
            dates[path.stem[:8]] += 1
        all_samples += samples
        all_files += len(files)
        all_duplicates += duplicates
        raw[gesture] = {
            "recordings": len(files),
            "distinct_samples": samples,
            "repeated_consecutive_samples": duplicates,
            "nominal_duration_seconds": samples / FS_HZ,
            "recording_length_samples": {
                "minimum": min(lengths),
                "maximum": max(lengths),
                "mean": sum(lengths) / len(lengths),
            },
        }

    split_counts = defaultdict(Counter)
    split_originals = Counter()
    split_augmented = Counter()
    split_rows = []
    with (ROOT / "Data_augment/data_split/split.csv").open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            split_rows.append(row)
            split_counts[row["split"]][row["class"]] += 1
            if row["speed"]:
                split_augmented[row["split"]] += 1
            else:
                split_originals[row["split"]] += 1

    return {
        "sensor_columns": [
            "ACC_X",
            "ACC_Y",
            "ACC_Z",
            "GYRO_X",
            "GYRO_Y",
            "GYRO_Z",
        ],
        "sensor": {
            "part": "LSM6DSO32",
            "interface": "SPI",
            "accelerometer_range": "+/-4 g",
            "raw_format": "int16 sensor units",
            "sampling_rate_hz": FS_HZ,
        },
        "classes": list(CLASSES),
        "original_recordings": {
            "total": all_files,
            "raw_sensor_samples_including_repeated_reads": all_raw_samples,
            "distinct_samples": all_samples,
            "repeated_consecutive_samples_removed": all_duplicates,
            "nominal_total_duration_seconds": all_samples / FS_HZ,
            "recording_dates": dict(sorted(dates.items())),
            "documented_users": None,
            "by_class": raw,
        },
        "split": {
            "strategy": "whole-recording stratified split performed before training-only augmentation",
            "seed": 1,
            "target_train_examples_per_class": 1000,
            "validation_fraction": 0.2,
            "test_fraction": 0.2,
            "normalization_fit": "training recordings only",
            "counts_by_split_and_class": {
                split: {gesture: split_counts[split][gesture] for gesture in CLASSES}
                for split in ("train", "val", "test")
            },
            "original_recordings_by_split": dict(sorted(split_originals.items())),
            "augmented_training_examples": split_augmented["train"],
            "total_split_rows": len(split_rows),
        },
        "augmentation": {
            "speed_range": [0.8, 1.2],
            "size_range": [0.8, 1.2],
            "sensor_z_rotation_degrees": [-15.0, 15.0],
            "added_accelerometer_noise_std_raw": 30.0,
            "added_gyroscope_noise_std_raw": 60.0,
            "applied_to": "training split only",
        },
        "recorder": recorder_summary(),
        "limitations": [
            "The files do not show which of the two people made which recording.",
            "Neither person was kept out of training, so the results apply to these two people and the recordings made for this project, not to new users.",
        ],
    }


def response_metrics(b, a, frequencies: tuple[float, ...]) -> dict:
    _, response = signal.freqz(b, a, worN=262144, fs=FS_HZ)
    # Recompute frequencies so the point measurements can be rounded and serialized safely.
    grid = np.linspace(0.0, FS_HZ / 2.0, 262144, endpoint=False)
    _, response = signal.freqz(b, a, worN=grid, fs=FS_HZ)
    magnitude_db = 20.0 * np.log10(np.maximum(np.abs(response), 1e-15))
    points = {}
    for frequency in frequencies:
        _, point = signal.freqz(b, a, worN=[frequency], fs=FS_HZ)
        points[str(frequency)] = {
            "gain_db": float(20.0 * np.log10(max(abs(point[0]), 1e-15))),
            "magnitude": float(abs(point[0])),
        }
    band25_40 = (grid >= 25.0) & (grid <= 40.0)
    pass0_5 = (grid >= 0.0) & (grid <= 5.0)
    return {
        "point_response": points,
        "passband_0_to_5_hz": {
            "minimum_gain_db": float(magnitude_db[pass0_5].min()),
            "maximum_gain_db": float(magnitude_db[pass0_5].max()),
            "maximum_attenuation_db": float(-magnitude_db[pass0_5].min()),
        },
        "candidate_noise_band_25_to_40_hz": {
            "minimum_attenuation_db": float(-magnitude_db[band25_40].max()),
            "maximum_attenuation_db": float(-magnitude_db[band25_40].min()),
            "source": "25-40 Hz is the repository's synthetic vibration-band model, not a measured ambient-noise reference.",
        },
    }


def serializable_complex(value: complex) -> dict[str, float]:
    return {"real": float(value.real), "imaginary": float(value.imag)}


def original_recordings(splits: tuple[str, ...]) -> dict[str, list[np.ndarray]]:
    """Unaugmented recordings by class, six channels, repeated samples removed."""
    channels = ("ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z")
    recordings = {gesture: [] for gesture in CLASSES}
    with (ROOT / "Data_augment/data_split/split.csv").open(newline="", encoding="utf-8") as stream:
        rows = [r for r in csv.DictReader(stream) if r["split"] in splits and not r["speed"]]
    names = {(row["split"], row["class"]) for row in rows}
    for split, gesture in sorted(names):
        for path in sorted((ROOT / "Data_augment/data_split" / split / gesture).glob("*.csv")):
            if not any(path.stem == Path(value).stem for value in ORIGINAL_NAMES):
                continue
            with path.open(encoding="utf-8") as stream:
                header = stream.readline().strip().split(",")
            data = np.loadtxt(path, delimiter=",", skiprows=1, ndmin=2)
            data = data[:, [header.index(channel) for channel in channels]]
            keep = np.r_[True, np.any(data[1:] != data[:-1], axis=1)]
            recordings[gesture].append(data[keep])
    return recordings


def measured_filter_performance() -> dict:
    """Noise attenuation and distortion on unaugmented training and validation recordings."""
    recordings = original_recordings(("train", "val"))
    sos = signal.butter(IIR_ORDER, CUTOFF_HZ, btype="lowpass", fs=FS_HZ, output="sos")
    iir_b, iir_a = signal.sos2tf(sos)
    designs = {
        "fir": (signal.firwin(FIR_TAPS, CUTOFF_HZ, fs=FS_HZ), np.array([1.0])),
        "iir": (iir_b, iir_a),
    }
    settle = 52
    result = {}
    for name, (b, a) in designs.items():
        attenuation, distortion, idle_ratio = [], [], []
        for gesture, items in recordings.items():
            for data in items:
                if len(data) < settle + 104:
                    continue
                filtered = signal.lfilter(b, a, data, axis=0)[settle:]
                raw = data[settle:]
                window = np.hanning(len(raw))[:, None]
                frequency = np.fft.rfftfreq(len(raw), 1.0 / FS_HZ)
                spectrum = np.fft.rfft((raw - raw.mean(axis=0)) * window, axis=0)
                output = np.fft.rfft((filtered - filtered.mean(axis=0)) * window, axis=0)
                noise = (frequency >= 25.0) & (frequency <= 40.0)
                if gesture == "idle":
                    attenuation.append(
                        10.0 * np.log10(
                            (np.abs(spectrum[noise]) ** 2).sum(axis=0)
                            / (np.abs(output[noise]) ** 2).sum(axis=0)
                        )
                    )
                    idle_ratio.append(filtered.std(axis=0) / raw.std(axis=0))
                else:
                    # Shift out the delay at 1 Hz, then compare the 0.5-5 Hz gesture band.
                    _, delay = signal.group_delay((b, a), w=[1.0], fs=FS_HZ)
                    shift = int(round(float(delay[0])))
                    raw, filtered = raw[: len(raw) - shift], filtered[shift:]
                    window = np.hanning(len(raw))[:, None]
                    frequency = np.fft.rfftfreq(len(raw), 1.0 / FS_HZ)
                    spectrum = np.fft.rfft((raw - raw.mean(axis=0)) * window, axis=0)
                    aligned = np.fft.rfft((filtered - filtered.mean(axis=0)) * window, axis=0)
                    aligned *= np.exp(2j * np.pi * frequency * (delay[0] - shift) / FS_HZ)[:, None]
                    band = (frequency >= 0.5) & (frequency <= 5.0)
                    distortion.append(
                        np.sqrt(
                            (np.abs(aligned[band] - spectrum[band]) ** 2).sum(axis=0)
                            / (np.abs(spectrum[band]) ** 2).sum(axis=0)
                        )
                    )
        result[name] = {
            "noise_attenuation_25_to_40_hz_db": float(np.median(np.concatenate(attenuation))),
            "idle_standard_deviation_ratio": float(np.median(np.concatenate(idle_ratio))),
            "gesture_band_distortion_0_5_to_5_hz": float(np.median(np.concatenate(distortion))),
        }
    result["idle_recordings"] = len(attenuation)
    result["gesture_recordings"] = len(distortion)
    result["method"] = (
        "Medians over recordings and the six channels, unaugmented training and validation data, "
        "nominal 104 Hz, first 0.5 s discarded. Attenuation is the 25-40 Hz power ratio on idle "
        "recordings. Distortion is the relative RMS difference to the raw signal in the 0.5-5 Hz "
        "band on gesture recordings after removing the filter delay at 1 Hz."
    )
    return result


def filter_summary() -> dict:
    fir_b = signal.firwin(FIR_TAPS, CUTOFF_HZ, fs=FS_HZ)
    sos = signal.butter(IIR_ORDER, CUTOFF_HZ, btype="lowpass", fs=FS_HZ, output="sos")
    iir_b, iir_a = signal.sos2tf(sos)
    _, iir_group_delay = signal.group_delay((iir_b, iir_a), w=[1.0], fs=FS_HZ)
    frequencies = (1.0, 5.0, 8.0, 12.0, 25.0, 40.0)

    vhdl_b = np.array([2825, 5650, 2825]) / 2.0**16
    vhdl_a = np.array([1.0, -87353 / 2.0**16, 33118 / 2.0**16])
    return {
        "common": {
            "sampling_rate_hz": FS_HZ,
            "cutoff_frequency_hz": CUTOFF_HZ,
            "filter_position": "before normalization, window formation, and SNN spike encoding",
            "causal": True,
            "state_across_recordings": False,
        },
        "raw": {
            "transfer_function_b": [1.0],
            "transfer_function_a": [1.0],
            "delay_samples": 0.0,
            "delay_ms": 0.0,
        },
        "fir": {
            "type": "windowed-sinc FIR designed with scipy.signal.firwin",
            "taps": FIR_TAPS,
            "linear_phase": True,
            "coefficients": fir_b.tolist(),
            "delay_samples": (FIR_TAPS - 1) / 2.0,
            "delay_ms": (FIR_TAPS - 1) / (2.0 * FS_HZ) * 1000.0,
            "theoretical_response": response_metrics(fir_b, [1.0], frequencies),
            "implementation_status": "Vivado FIR Compiler core per channel: 16-bit input, 16-bit coefficients with 15 fractional bits, 32-bit full-precision output with 15 fractional bits.",
        },
        "iir": {
            "type": "Butterworth in software; second-order direct form in checked-in VHDL",
            "order": IIR_ORDER,
            "transfer_function_b": iir_b.tolist(),
            "transfer_function_a": iir_a.tolist(),
            "sections": sos.tolist(),
            "poles": [serializable_complex(value) for value in np.roots(iir_a)],
            "stable_float": bool(np.all(np.abs(np.roots(iir_a)) < 1.0)),
            "delay_at_1_hz_samples": float(iir_group_delay[0]),
            "delay_at_1_hz_ms": float(iir_group_delay[0]) / FS_HZ * 1000.0,
            "theoretical_response": response_metrics(iir_b, iir_a, frequencies),
            "vhdl_quantization": {
                "input_fractional_bits": 15,
                "coefficient_fractional_bits": 16,
                "coefficient_width_bits": 18,
                "state_width_bits": 32,
                "multiplier_accumulator_width_bits": 53,
                "quantized_b": vhdl_b.tolist(),
                "quantized_a": vhdl_a.tolist(),
                "quantized_poles": [
                    serializable_complex(value) for value in np.roots(vhdl_a)
                ],
                "stable_after_quantization": bool(np.all(np.abs(np.roots(vhdl_a)) < 1.0)),
                "state_processing_cycles_after_valid": 7,
                "saturation": "32-bit signed output",
            },
        },
        "measured": measured_filter_performance(),
        "fixed_point_verification": {
            **read_json(Path(__file__).with_name("filter_check") / "result.json"),
            "method": "Simulation of IIR.vhd and the FIR core netlist, compared with the floating-point filters. Input: validation recordings, full-scale steps and full-range noise. Errors are in sensor counts.",
        },
    }


def parse_hls_snn_resources() -> dict:
    result = {}
    for variant in VARIANTS:
        path = ROOT / f"SNN_Test/ip/snn_{variant}/ip/hdl/vhdl/snn_imu.vhd"
        text = path.read_text(encoding="utf-8")
        match = re.search(
            r"HLS_INPUT_PART=([^,}]+),HLS_INPUT_CLOCK=([0-9.]+),.*?"
            r"HLS_SYN_CLOCK=([0-9.]+),HLS_SYN_LAT=(\d+),HLS_SYN_TPT=([^,]+),"
            r"HLS_SYN_MEM=(\d+),HLS_SYN_DSP=(\d+),HLS_SYN_FF=(\d+),"
            r"HLS_SYN_LUT=(\d+)",
            text,
            re.DOTALL,
        )
        if not match:
            raise RuntimeError(f"Could not parse HLS metadata from {path}")
        clock_ns = float(match.group(2))
        latency_cycles = int(match.group(4))
        result[variant] = {
            "device": match.group(1),
            "target_clock_period_ns": clock_ns,
            "target_clock_frequency_mhz": 1000.0 / clock_ns,
            "estimated_clock_period_ns": float(match.group(3)),
            "latency_cycles": latency_cycles,
            "latency_ms_at_target_clock": latency_cycles * clock_ns / 1_000_000.0,
            "theoretical_maximum_window_rate_hz_at_target_clock": 1e9 / clock_ns / latency_cycles,
            "bram_or_memory_elements": int(match.group(6)),
            "dsp": int(match.group(7)),
            "ff": int(match.group(8)),
            "lut": int(match.group(9)),
            "throughput_field": match.group(5),
            "source": "CORE_GENERATION_INFO in packaged HLS RTL",
        }
    return result


def parse_hls_cnn_resources() -> dict:
    result = {}
    for variant in VARIANTS:
        rtl_dir = (
            EXTERNAL_VITIS_ROOT / f"CNN_{variant.upper()}" / f"CNN_{variant.upper()}"
            / "hls/impl/ip/hdl/verilog"
        )
        rtl_files = sorted(rtl_dir.glob("*hls_network*.v")) if rtl_dir.is_dir() else []
        metadata = None
        for path in rtl_files:
            text = path.read_text(encoding="utf-8", errors="replace")
            match = re.search(
                r"HLS_INPUT_PART=([^,}]+),HLS_INPUT_CLOCK=([0-9.]+),.*?"
                r"HLS_SYN_CLOCK=([0-9.]+),HLS_SYN_LAT=(\d+),HLS_SYN_TPT=([^,]+),"
                r"HLS_SYN_MEM=(\d+),HLS_SYN_DSP=(\d+),HLS_SYN_FF=(\d+),"
                r"HLS_SYN_LUT=(\d+)",
                text,
                re.DOTALL,
            )
            if match:
                metadata = (path, match)
                break
        if metadata is None:
            result[variant] = {
                "available": False,
                "reason": f"No CNN Vitis HLS report found under {EXTERNAL_VITIS_ROOT}",
            }
            continue
        path, match = metadata
        clock_ns = float(match.group(2))
        latency_cycles = int(match.group(4))
        report_path = (
            EXTERNAL_VITIS_ROOT / f"CNN_{variant.upper()}" / f"CNN_{variant.upper()}"
            / "hls/syn/report/csynth.rpt"
        )
        report_text = report_path.read_text(encoding="utf-8", errors="replace")
        top_line = next(
            line
            for line in report_text.splitlines()
            if line.startswith("|+ hls_network ")
        )
        input_loop_line = next(
            line
            for line in report_text.splitlines()
            if line.startswith("|  o VITIS_LOOP_265_1 ")
        )
        top_columns = [column.strip() for column in top_line.split("|")]
        input_loop_columns = [
            column.strip() for column in input_loop_line.split("|")
        ]
        slack = float(top_columns[10])
        interval_cycles = int(top_columns[5])
        resource_values = {
            name: int(re.match(r"\d+", top_columns[index]).group())
            for name, index in (
                ("bram_18k", 11),
                ("dsp", 12),
                ("ff", 13),
                ("lut", 14),
            )
        }
        input_trip_count = int(input_loop_columns[6])
        result[variant] = {
            "available": True,
            "project_root": str(
                EXTERNAL_VITIS_ROOT / f"CNN_{variant.upper()}"
            ),
            "device": match.group(1),
            "target_clock_period_ns": clock_ns,
            "target_clock_frequency_mhz": 1000.0 / clock_ns,
            "estimated_clock_period_ns": float(match.group(3)),
            "estimated_fmax_mhz": 1000.0 / float(match.group(3)),
            "latency_cycles": latency_cycles,
            "interval_cycles": interval_cycles,
            "latency_ms_at_target_clock": latency_cycles * clock_ns / 1_000_000.0,
            "theoretical_maximum_window_rate_hz_at_target_clock": (
                1e9 / clock_ns / interval_cycles
            ),
            **resource_values,
            "throughput_field": match.group(5),
            "timing_slack_ns": slack,
            "timing_status": "passes functional synthesis but reports a timing issue",
            "input_buffer_trip_count": input_trip_count,
            "input_window_samples": input_trip_count // 6,
            "utilization": {
                "bram_percent_of_device": resource_values["bram_18k"] / 280.0 * 100.0,
                "dsp_percent_of_device": resource_values["dsp"] / 220.0 * 100.0,
                "ff_percent_of_device": resource_values["ff"] / 106400.0 * 100.0,
                "lut_percent_of_device": resource_values["lut"] / 53200.0 * 100.0,
            },
            "source_rtl_metadata": str(path),
            "source_report": str(report_path),
            "source_note": "Aggregate resource counts are read from the top-level csynth.rpt row; CORE_GENERATION_INFO omits the DSP count.",
        }
    return result


def external_vivado_implementation() -> dict:
    """Manually extracted values from the completed static Vivado implementation."""
    report_root = EXTERNAL_VIVADO_ROOT / "block_RAM.runs"
    implementation = report_root / "impl_1"
    return {
        "available": True,
        "project": str(EXTERNAL_VIVADO_ROOT / "block_RAM.xpr"),
        "scope": "TOP_wrapper IMU reader, PS7, SmartConnect, AXI GPIO, and 8 KiB BRAM.",
        "tool_version": "Vivado 2026.1",
        "build_date": "2026-11-25",
        "device": "xc7z020clg400-1",
        "design_state": "fully routed",
        "utilization": {
            "slice_luts": {
                "used": 1352,
                "available": 53200,
                "percent": 2.54,
            },
            "lut_as_logic": 1223,
            "lut_as_memory": 129,
            "lut_distributed_ram": 88,
            "lut_shift_register": 41,
            "slice_registers": {
                "used": 1247,
                "available": 106400,
                "percent": 1.17,
            },
            "flip_flops": 1235,
            "latches": 12,
            "block_ram_tiles": {
                "used": 2,
                "available": 140,
                "percent": 1.43,
            },
            "ramb36": 2,
            "ramb18": 0,
            "dsp": {
                "used": 0,
                "available": 220,
                "percent": 0.0,
            },
            "slices": 486,
            "bonded_iob": 4,
            "control_sets": 112,
            "clock_buffers": 2,
        },
        "timing": {
            "clock": "clk_fpga_0",
            "frequency_mhz": 100.0,
            "period_ns": 10.0,
            "worst_negative_slack_ns": 2.35,
            "total_negative_slack_ns": 0.0,
            "failing_setup_endpoints": 0,
            "total_setup_endpoints": 4228,
            "worst_hold_slack_ns": 0.017,
            "total_hold_slack_ns": 0.0,
            "failing_hold_endpoints": 0,
            "worst_pulse_width_slack_ns": 3.75,
            "timing_constraints_met": True,
            "unconstrained_internal_endpoints": 101,
            "non_clocked_sequential_cells": 51,
            "non_clocked_latches": 12,
            "input_ports_without_delay": 1,
            "output_ports_without_delay": 3,
            "note": "The constrained 100 MHz paths meet timing, but generated/non-clocked IMU paths remain unconstrained and are a separate design-quality warning.",
        },
        "power_estimate": {
            "total_on_chip_w": 1.413,
            "dynamic_w": 1.275,
            "static_w": 0.138,
            "ps7_w": 1.256,
            "clocks_w": 0.007,
            "slice_logic_w": 0.004,
            "signals_w": 0.004,
            "block_ram_w": 0.003,
            "io_w": "<0.001",
            "junction_temperature_c": 41.3,
            "confidence": "Low",
            "simulation_activity_file": None,
            "boundary": "routed full Zynq device estimate including PS7, SmartConnect, IMU reader, AXI BRAM, and GPIO",
        },
        "routing": {
            "logical_nets": 4423,
            "routable_nets": 2445,
            "fully_routed_nets": 2445,
            "nets_with_errors": 0,
        },
        "drc": {
            "error_count": 0,
            "warning_rule": "PDRC-153",
            "warning_count": 4,
            "warning": "gated clocks in IMU CTRL outputs (MOSI, SCLK, CS, and data register)",
        },
        "methodology": {
            "timing_17_non_clocked_sequential_cell": 51,
            "timing_20_non_clocked_latch": 12,
            "latch_1_existing_latches": 1,
        },
        "artifacts": {
            "utilization_report": str(
                implementation / "TOP_wrapper_utilization_placed.rpt"
            ),
            "timing_report": str(
                implementation / "TOP_wrapper_timing_summary_routed.rpt"
            ),
            "power_report": str(
                implementation / "TOP_wrapper_power_routed.rpt"
            ),
            "drc_report": str(
                implementation / "TOP_wrapper_drc_routed.rpt"
            ),
            "route_status_report": str(
                implementation / "TOP_wrapper_route_status.rpt"
            ),
            "full_bitstream": str(
                implementation / "TOP_wrapper.bit"
            ),
        },
    }


def dfx_vivado_implementation() -> dict:
    """Parse the routed reports of every DFX configuration of the full design."""
    configurations = {}
    for run, network, imu_filter in DFX_RUNS:
        run_dir = DFX_VIVADO_ROOT / "assign3_vivado.runs" / run

        def report(name: str) -> str:
            return (run_dir / f"main_wrapper_{name}.rpt").read_text(
                encoding="utf-8", errors="replace"
            )

        utilization = report("utilization_placed")
        used = {}
        for key, label in (
            ("slice_luts", "Slice LUTs"),
            ("slice_registers", "Slice Registers"),
            ("block_ram_tiles", "Block RAM Tile"),
            ("dsp", "DSPs"),
        ):
            match = re.search(
                rf"^\|\s*{label}\s*\|([^\n]+)\|\s*$", utilization, re.MULTILINE
            )
            if not match:
                raise RuntimeError(f"{run}: no {label} row in utilization report")
            columns = [column.strip() for column in match.group(1).split("|")]
            used[key] = {
                "used": int(columns[0]),
                "available": int(columns[3]),
                "percent": float(columns[4]),
            }

        final_timing = run_dir / "main_wrapper_timing_summary_postroute_physopted.rpt"
        timing_text = report(
            "timing_summary_postroute_physopted"
            if final_timing.is_file()
            else "timing_summary_routed"
        )
        timing_row = re.search(
            r"WNS\(ns\)[^\n]*\n[-\s]+\n([^\n]+)", timing_text
        ).group(1).split()
        power_text = report("power_routed")

        def power(label: str) -> float:
            return float(
                re.search(rf"\|\s*{re.escape(label)}\s*\|\s*([0-9.]+)", power_text).group(1)
            )

        route = report("route_status")

        def nets(label: str) -> int:
            return int(re.search(rf"# of {label}\.*\s*:\s*(\d+)", route).group(1))

        configurations[run] = {
            "network": network,
            "imu_filter": imu_filter,
            "utilization": used,
            "worst_negative_slack_ns": float(timing_row[0]),
            "failing_setup_endpoints": int(timing_row[2]),
            "worst_hold_slack_ns": float(timing_row[4]),
            "failing_hold_endpoints": int(timing_row[6]),
            "routable_nets": nets("routable nets"),
            "fully_routed_nets": nets("fully routed nets"),
            "nets_with_errors": nets("nets with routing errors"),
            "power_w": {
                "total_on_chip": power("Total On-Chip Power (W)"),
                "dynamic": power("Dynamic (W)"),
                "static": power("Device Static (W)"),
            },
            "power_confidence": re.search(
                r"\|\s*Confidence Level\s*\|\s*(\w+)", power_text
            ).group(1),
            "report_date": re.search(r"\| Date\s*:\s*([^\n|]+)", utilization).group(1).strip(),
        }
    return {
        "project": str(DFX_VIVADO_ROOT / "assign3_vivado.xpr"),
        "scope": "Full design: PS7, interconnect, IMU reader, BRAM, network partition and IMU filter partition.",
        "device": "xc7z020clg400-1",
        "clock_frequency_mhz": 100.0,
        "configurations": configurations,
        "note": "Utilization covers the whole device in each configuration, static logic included. Power is a vectorless tool estimate.",
    }


def network_core_utilization() -> dict:
    """Post-synthesis utilization of each network core on its own."""
    result = {}
    for model in ("CNN", "SNN"):
        for variant in VARIANTS:
            name = f"{model}_{variant.upper()}"
            path = (
                DFX_VIVADO_ROOT / "assign3_vivado.runs" / f"{name}_inst_0_{name}_0_0_synth_1"
                / f"{name}_inst_0_{name}_0_0_utilization_synth.rpt"
            )
            text = path.read_text(encoding="utf-8", errors="replace")
            result[name.lower()] = {
                key: float(re.search(rf"^\|\s*{label}\s*\|\s*([0-9.]+)", text, re.MULTILINE).group(1))
                for key, label in (
                    ("lut", r"Slice LUTs\*?"), ("ff", "Slice Registers"),
                    ("bram", "Block RAM Tile"), ("dsp", "DSPs"),
                )
            }
    return result


def filter_costs(dfx: dict) -> dict:
    """Resources, timing and latency of the IMU filter partition alone.

    The values are measured by hand on the routed checkpoints (see "method" in the
    file). Measure them again after a new build.
    """
    cost = read_json(ROOT / "Summary/filter_check/partition.json")
    for run in dfx["configurations"].values():
        name = run["imu_filter"].lower()
        if run["network"] != f"CNN_{name.upper()}" or name not in cost:
            continue
        # A path inside the partition cannot be worse than the worst path of the design.
        if cost[name]["worst_setup_slack_ns"] < run["worst_negative_slack_ns"] - 1e-6:
            raise RuntimeError(f"filter_check/partition.json does not match the {name} build")
        cost[name]["sets_design_worst_slack"] = (
            abs(cost[name]["worst_setup_slack_ns"] - run["worst_negative_slack_ns"]) < 1e-6
        )
    return cost


def board_timing() -> dict:
    """Times measured on the board by UART_uploader/measure_timing.py, in microseconds."""
    steps = defaultdict(dict)
    swaps = defaultdict(dict)
    with (ROOT / "UART_uploader/timing_results.csv").open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            values = {"n": int(row["n"])} | {
                key: float(row[key]) for key in ("mean_us", "std_us", "min_us", "max_us")
            }
            name = row["network"].lower().replace(" ", "_")
            if row["command"].startswith("TIMING DFX"):
                swaps[name.removeprefix("cnn_")][row["step"]] = values
            elif row["command"].startswith("TIMING"):
                steps[name][row["step"]] = values
    if len(steps) != 6 or set(swaps) != set(VARIANTS):
        raise RuntimeError("timing_results.csv does not cover all networks and filters")

    log = (ROOT / "UART_uploader/timing_log.txt").read_text(encoding="utf-8")
    counters = {"runs": 0, "samples": 0, "repeated": 0, "missed": 0}
    for section in re.split(r"^> ", log, flags=re.MULTILINE)[1:]:
        if section.startswith("TIMING"):  # SAMPLE TEST loses samples on purpose
            values = re.search(r"SAMPLES total=(\d+) repeated=(\d+) missed=(\d+)", section)
            counters["runs"] += 1
            for key, value in zip(("samples", "repeated", "missed"), values.groups()):
                counters[key] += int(value)
    test = re.search(r"SAMPLE TEST missed_before=(\d+) interrupts_blocked_ms=(\d+) missed_after=(\d+)", log)
    loads = re.findall(r"DFX MANY \w+ bytes (\d+) transfer_us ([\d.]+) isolated_us ([\d.]+)", log)
    return {
        "source": "UART_uploader/timing_results.csv and timing_log.txt",
        "steps": dict(steps),
        "swaps": dict(swaps),
        "sample_counters": counters,
        "blocked_interrupt_test": {
            "missed_before": int(test[1]), "blocked_ms": int(test[2]), "missed_after": int(test[3]),
        },
        "filter_load": {
            "n": len(loads),
            "transfer_mean_us": float(np.mean([float(load[1]) for load in loads])),
            "isolated_mean_us": float(np.mean([float(load[2]) for load in loads])),
        },
    }


def board_replay_results() -> dict:
    groups = defaultdict(list)
    with BOARD_RESULTS.open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            groups[(row["network"].lower(), row["filter"].lower())].append(row)
    output = {}
    for (model, variant), rows in sorted(groups.items()):
        matrix = [[0 for _ in CLASSES] for _ in CLASSES]
        for row in rows:
            matrix[int(row["expected_index"])][int(row["predicted_index"])] += 1
        output[f"{model}_{variant}"] = confusion_metrics(matrix)
    windows = {item["total"] for item in output.values()}
    if len(output) != 6 or len(windows) != 1:
        raise RuntimeError(f"Incomplete board replay: { {k: v['total'] for k, v in output.items()} }")
    return output


def cnn_normalization(variant: str) -> dict:
    with np.load(
        ROOT / f"train_CNN/models/gesture_cnn_1d_{variant}_normalization.npz"
    ) as values:
        return {key: values[key].astype(float).tolist() for key in ("mean", "std")}


def bitstream_summary() -> dict:
    bitstreams = {}
    root = ROOT / "vitis_MAIN_application/partial_bitstreams"
    for model in ("cnn", "snn"):
        for variant in VARIANTS:
            path = root / f"main_i_CNN_RAW_0_{model.upper()}_{variant.upper()}_inst_0_partial.bin"
            bitstreams[f"{model}_{variant}"] = {
                "bytes": path.stat().st_size,
                "bits": path.stat().st_size * 8,
                "pcap_32_bit_words": path.stat().st_size // 4,
                "path": str(path.relative_to(ROOT)),
            }
    for variant, name in (("raw", "NONE"), ("fir", "FIR"), ("iir", "IIR")):
        path = root / f"main_i_MANY_IIR_0_MANY_{name}_inst_{1 if variant == 'iir' else 0}_partial.bin"
        bitstreams[f"filter_{variant}"] = {
            "bytes": path.stat().st_size,
            "bits": path.stat().st_size * 8,
            "pcap_32_bit_words": path.stat().st_size // 4,
            "path": str(path.relative_to(ROOT)),
        }
    return bitstreams


def git_value(*args: str) -> str:
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def recorder_summary() -> dict:
    """Recording counts, resting acceleration and movement per axis."""
    root = ROOT / "IMU_recorder/recordings"
    counts = {
        label: Counter(path.name[:8] for path in (root / label).glob("*.csv"))
        for label in CLASSES
    }
    dates = sorted(set().union(*counts.values()))
    acceleration = {
        label: [
            np.loadtxt(path, delimiter=",", skiprows=1, ndmin=2)[:, 1:4] / 8192
            for path in sorted((root / label).glob("*.csv"))
        ]
        for label in CLASSES
    }
    idle = [np.median(data, axis=0) for data in acceleration["idle"]]

    return {
        "median_acceleration_std_g": {
            label: np.median([data.std(axis=0) for data in recordings], axis=0).tolist()
            for label, recordings in acceleration.items()
        },
        "directory": "IMU_recorder",
        "dates": [f"{date[:4]}-{date[4:6]}-{date[6:]}" for date in dates],
        "recordings_by_class_and_date": {
            label: [counts[label][date] for date in dates] for label in CLASSES
        },
        "idle_median_acceleration_g": np.median(idle, axis=0).tolist(),
    }


# Sentences copied from project-description.pdf, one for each requirement below.
REQUIREMENT_QUOTES = {
    "Four gestures plus idle, repeated recordings":
        "Include at least four motion classes, such as circle, square, triangle, and straight-line stroke, plus an idle/no-gesture class.",
    "Split before windowing; normalization from training data only":
        "keep each recording entirely within one split and fit normalization using training data only.",
    "Dataset documentation":
        "Define gesture execution, sensor placement, axes, and the start/end procedure.",
    "FIR and IIR design":
        "Justify sampling frequency, filter type, cutoff frequencies, order, coefficients, and passband/stopband specifications",
    "Raw/FIR/IIR traces, measured noise attenuation and distortion":
        "quantify noise attenuation over a justified band, distortion, and delay without assuming a noise-free reference.",
    "Fixed-point filters checked against floating point":
        "Verify fixed-point filters against floating-point references, checking coefficient quantization, accumulator range, overflow, and IIR stability.",
    "Choice of deployment filter":
        "Select a deployment filter based on recognition quality, delay, and cost.",
    "Trained CNN with raw, FIR and IIR input; effect of fixed point":
        "Document any quantization or fixed-point formats and their effect on recognition.",
    "Spike encoding, neuron model, training, activity and one trade-off":
        "Measure spike activity and investigate at least one trade-off, such as encoding",
    "CNN and SNN inference in PL, with implementation results":
        "Develop synthesizable CNN and SNN inference components using HDL or high-level synthesis.",
    "Prediction agreement with software":
        "Verify each hardware model against its software reference using identical inputs; report numerical deviations and prediction agreement.",
    "Reset, handshake, boundary and malformed-sample tests":
        "Test reset, framing, applicable handshakes, buffer boundaries, and missing/malformed samples in simulation and on the board.",
    "Filter resources and timing, separate from inference":
        "Report PL filter resource use and timing separately from inference.",
    "Live recognition with both models":
        "Test both filter alternatives and demonstrate live recognition with both models using your selected filter.",
    "UART output with model, gesture and timestamp or sequence number":
        "Output the model identifier, predicted gesture, and a timestamp or sequence number.",
    "Delay of each step, measured":
        "Measure acquisition/windowing delay, filtering and other preprocessing, transfers, inference, and output overhead separately",
    "No samples silently dropped":
        "Report sustainable sampling and prediction rates and show that data are not silently dropped.",
    "Six configurations on the full test set, software and board":
        "Evaluate six configurations: CNN and SNN each with raw, FIR-filtered, and IIR-filtered inputs.",
    "Same inputs for both models":
        "Use identical splits, labels, recordings, and window durations",
    "Repeated timing measurements with variability":
        "report repeated timing measurements with run counts and variability.",
    "Power and energy":
        "Support performance and energy claims with measurements or clearly labeled estimates",
    "Drawing speed, orientation and execution changes":
        "discuss errors under changes in drawing speed, sensor orientation, and gesture execution.",
    "Conclusion on the preferred model":
        "Conclude which model is preferable for the tested setup",
    "Runtime swap of CNN and SNN in one partition":
        "Implement the CNN and SNN accelerators as alternative reconfigurable modules occupying the same PL reconfigurable partition.",
    "Verified CNN to SNN to CNN sequence":
        "Demonstrate CNN → SNN → CNN switching",
    "Reconfiguration time and total downtime":
        "Report partial-bitstream sizes, reconfiguration time, total inference downtime including initialization, and buffering or data loss.",
    "Shared filter outside the network partition":
        "Keep the shared FIR/IIR preprocessing outside the swappable neural-network partition, in PS or static PL as documented.",
    "System block diagram and data-flow diagram":
        "Explain the developed components and interfaces using a system block diagram and a dataflow or control-flow diagram.",
    "Source code and build instructions":
        "Submit the source code for both models, data acquisition/preprocessing and spike encoding, training and evaluation configurations, trained weights, hardware design and build instructions",
}


def requirement_coverage() -> list[dict]:
    """Manual assessment against project-description.pdf, reviewed 2026-12-26."""
    done, partial, missing = "complete", "partial", "incomplete"
    rows = (
        ("1 Dataset", "Four gestures plus idle, repeated recordings", done,
         "1030 recordings of five classes on three dates.", None),
        ("1 Dataset", "Split before windowing; normalization from training data only", done,
         "Whole-recording split, 206 validation and 206 test recordings; augmentation on training data only.", None),
        ("1 Dataset", "Dataset documentation", done,
         "Two people, how gestures are made, sensor placement and axes, drawing plane, start/stop procedure, file format, units, labels and counts.", None),
        ("2 Filters", "FIR and IIR design", done,
         "31-tap FIR and 2nd-order Butterworth IIR at 8 Hz: coefficients, frequency responses and delay.", None),
        ("2 Filters", "Raw/FIR/IIR traces, measured noise attenuation and distortion", done,
         "Traces of one recording, and measurements over the training and validation recordings.", None),
        ("2 Filters", "Fixed-point filters checked against floating point", done,
         "Both PL filters simulated against the software filters, with full-scale input; IIR poles are stable after quantization.", None),
        ("2 Filters", "Choice of deployment filter", done,
         "IIR for both networks, justified by validation results, delay and cost.", None),
        ("3 CNN", "Trained CNN with raw, FIR and IIR input; effect of fixed point", done,
         "Keras reference and ap_fixed<16,8> results for all three.", None),
        ("4 SNN", "Spike encoding, neuron model, training, activity and one trade-off", done,
         "Delta encoding, LIF neurons, surrogate gradient, spike counts and a threshold sweep.", None),
        ("5 FPGA", "CNN and SNN inference in PL, with implementation results", done,
         "All six networks routed with timing met at 100 MHz and run on the board.", None),
        ("5 FPGA", "Prediction agreement with software", done,
         "All 1236 board predictions match the software emulation; CNN scores are identical.",
         "SNN scores cannot be read over UART, so only its predictions are compared."),
        ("5 FPGA", "Reset, handshake, boundary and malformed-sample tests", done,
         "Wrong length, malformed commands, NaN and Inf are rejected on the board. Missed samples are counted and filled.",
         "Simulation evidence, reset during inference, and uploads that stop partway, which block the application."),
        ("5 FPGA", "Filter resources and timing, separate from inference", done,
         "Resources, slack and latency of the filter partition alone.", None),
        ("6 System", "Live recognition with both models", done,
         "Tested live on the board by the project group. Sensor to UART runs for all six networks at about 10 predictions per second.", None),
        ("6 System", "UART output with model, gesture and timestamp or sequence number", done,
         "Each line has the model, filter, class, scores, a sequence number and the time of the newest sample.", None),
        ("6 System", "Delay of each step, measured", done,
         "Window copy, preparation, transfer, inference and output are measured on the board for all six networks. Filter time is from simulation.", None),
        ("6 System", "No samples silently dropped", done,
         "A timer interrupt samples at 104 Hz. Missed and repeated samples are counted, and were 0 in all timing runs.",
         "Samples lost between the sensor and the BRAM cannot be seen by the counters."),
        ("7 Comparison", "Six configurations on the full test set, software and board", done,
         "206 windows per configuration, with precision, recall and confusion matrices.", None),
        ("7 Comparison", "Same inputs for both models", done,
         "Same recordings, split, channels, windows, filters and normalization, in software and on the board.", None),
        ("7 Comparison", "Repeated timing measurements with variability", done,
         "100 predictions per network and 20 swaps per filter, with mean, standard deviation, minimum and maximum.", None),
        ("7 Comparison", "Power and energy", done, "Vivado power estimates, labelled as estimates; energy was not measured.", None),
        ("7 Comparison", "Drawing speed, orientation and execution changes", partial,
         "Covered by a statement: the recordings vary in speed, tilt and execution, and so does the test set.",
         "No separate robustness tests are reported, and errors are not split by condition."),
        ("7 Comparison", "Conclusion on the preferred model", partial, "A table compares accuracy, inference time and resources of both networks.",
         "The written conclusion."),
        ("DFX bonus", "Runtime swap of CNN and SNN in one partition", done,
         "All six networks swap over UART without a restart; partial-bitstream sizes are reported.", None),
        ("DFX bonus", "Verified CNN to SNN to CNN sequence", done,
         "Logged session without a restart; 10 of 10 replayed windows matched after each switch.", None),
        ("DFX bonus", "Reconfiguration time and total downtime", done,
         "Transfer, isolation and total downtime including the first inference. No samples were lost during the swaps.", None),
        ("DFX bonus", "Shared filter outside the network partition", done,
         "The filter has its own reconfigurable partition instead of static PL. This is a deliberate deviation, justified in the report. The filter state is kept during network swaps.", None),
        ("Submission", "System block diagram and data-flow diagram", done,
         "System overview with PS/PL boundary, data formats and rates, plus the exported Vivado diagrams.", None),
        ("Submission", "Source code and build instructions", done,
         "Sources, constraints, block diagrams and a README with every build step. The Vivado project is not included; its block designs are drawn from the diagrams.", None),
    )
    return [
        dict(zip(("task", "requirement", "status", "evidence", "missing"), row))
        | {"quote": REQUIREMENT_QUOTES[row[1]]}
        for row in rows
    ]


def build_summary() -> dict:
    software = parse_software_results()
    hls_snn = parse_hls_snn_resources()
    hls_cnn = parse_hls_cnn_resources()
    board = board_replay_results()
    board_windows = board["cnn_raw"]["total"]
    dfx = dfx_vivado_implementation()
    filters = filter_summary()

    cnn_layers = [
        {"type": "Conv1D", "filters": 8, "kernel_size": 5, "bias": False},
        {"type": "BatchNormalization", "epsilon": 1e-3},
        {"type": "ReLU"},
        {"type": "MaxPooling1D", "pool_size": 10},
        {"type": "Conv1D", "filters": 10, "kernel_size": 5, "bias": False},
        {"type": "BatchNormalization", "epsilon": 1e-3},
        {"type": "ReLU"},
        {"type": "MaxPooling1D", "pool_size": 2},
        {"type": "Conv1D", "filters": 14, "kernel_size": 3, "bias": True, "activation": "ReLU"},
        {"type": "GlobalAveragePooling1D"},
        {"type": "Dropout", "rate": 0.25},
        {"type": "Dense", "units": 5},
    ]
    cnn_results = software["cnn"]
    snn_results = software["snn"]
    all_conditions = []
    for model in ("cnn", "snn"):
        for variant in VARIANTS:
            row = software[model][variant].copy()
            row.update({"model": model.upper(), "filter": variant.upper()})
            all_conditions.append(row)

    return {
        "deployment_filter": {
            "cnn": "iir",
            "snn": "iir",
            "basis": "Chosen by hand on 2026-12-26 from validation results (train_*/training/*/history.json), delay and cost. Test results were not used.",
        },
        "metadata": {
            "title": "FPGA gesture recognizer report data",
            "generated_at_utc": datetime.now(timezone.utc).isoformat(),
            "repository": "BalderHolst/FPGA-gesture-recognizer",
            "git_commit": git_value("rev-parse", "HEAD"),
            "git_uncommitted_changes": bool(git_value("status", "--porcelain")),
            "git_commit_date": git_value("log", "-1", "--format=%cI"),
            "requirements_source": "project-description.pdf",
            "generation_script": "Summary/generate_summary.py",
            "scope": "Checked-in repository, exported Vitis HLS IP, DFX artifacts, Vivado block-design source, and the external assign3_vitis CNN HLS projects.",
            "external_vitis_project": str(EXTERNAL_VITIS_ROOT),
            "external_vivado_project": str(DFX_VIVADO_ROOT),
            "imu_only_vivado_project": str(EXTERNAL_VIVADO_ROOT),
        },
        "platform": {
            "board": "PYNQ-Z2",
            "device": "xc7z020clg400-1",
            "processing_system": "Zynq-7000 PS7",
            "accelerator_clock_frequency_mhz": 100.0,
            "uart_baud_rate": 115200,
            "vivado_source_version": "2026.1",
            "ps_pl_interfaces": [
                "AXI4-Lite slave control",
                "AXI4 master buffer access for accelerators",
                "8 KiB AXI BRAM shared with PS",
                "PS UART output",
            ],
            "partitioning": {
                "ps": "command handling, upload/replay preprocessing, normalization, SNN spike encoding, inference orchestration, DFX loading, UART",
                "pl": "IMU/SPI reader, optional runtime filter reconfigurable partition, CNN/SNN inference reconfigurable partition, BRAM",
            },
            "input_interface": "Vitis application uploads binary float32 windows or reads six PL BRAM IMU values",
            "output_message": "model identifier, filter, predicted class index/name, five class scores; sequence/timestamp logging is not implemented in the checked-in output path",
        },
        "dataset": dataset_summary(),
        "preprocessing": {
            "window_samples": 208,
            "window_duration_seconds": 208.0 / FS_HZ,
            "overlap": "one window per recording in the training/evaluation pipeline; live path uses a rolling 208-sample ring with 10 Hz evaluation",
            "common_filters": ["raw", "FIR 31 tap at 8 Hz", "IIR Butterworth order 2 at 8 Hz"],
            "cnn": {
                "channels": ["ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"],
                "window_selection": "identical to the SNN: 208 samples centered on gyroscope activity, same random seed and jitter",
                "normalization": "identical to the SNN: channel-wise mean/std fitted on filtered training recordings",
                "input_shape": [208, 6],
                "normalization_by_variant": {
                    variant: cnn_normalization(variant) for variant in VARIANTS
                },
            },
            "snn": {
                "channels": ["ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"],
                "window_selection": "208 samples centered on gyroscope activity; idle windows use a deterministic random center and up to 0.2 s jitter",
                "normalization": "channel-wise mean/std fitted on filtered training recordings",
                "signed_delta_encoding": {
                    "input_neurons": 12,
                    "layout": "ON/OFF pair for each of six channels",
                    "threshold_normalized_units": 0.3,
                    "reference_initialization": "first window sample",
                    "positive_delta": "ON spike and reference += threshold",
                    "negative_delta": "OFF spike and reference -= threshold",
                    "at_most_one_spike_per_input_neuron_per_step": True,
                },
            },
        },
        "filters": filters,
        "models": {
            "cnn": {
                "architecture": cnn_layers,
                "input_shape": [208, 6],
                "optimizer": {"name": "Adam", "learning_rate": 1e-3},
                "loss": "SparseCategoricalCrossentropy(from_logits=True)",
                "batch_size": 32,
                "maximum_epochs": 200,
                "early_stopping": {"monitor": "validation accuracy", "patience": 30, "restore_best_weights": True},
                "seed": 42,
                "class_weighting": "inverse class frequency",
                "parameter_count": {
                    "trainable": 1185,
                    "non_trainable": 36,
                    "total": 1221,
                    "method": "Keras 1D CNN: two BatchNorm layers add 16 and 20 trainable gamma/beta parameters and 16 and 20 non-trainable moving-statistic parameters",
                },
                "float32_parameter_storage_bytes": 1221 * 4,
                "multiply_accumulates_per_window": 208 * 5 * 6 * 8 + 20 * 5 * 8 * 10 + 10 * 3 * 10 * 14 + 14 * 5,
                "hardware_export": {
                    "effective_fused_parameter_count": 1167,
                    "data_format": "ap_fixed<16,8>",
                    "accumulator_format": "ap_fixed<20,12>",
                    "rounding": "AP_RND",
                    "data_saturation": "AP_SAT",
                    "accumulator_overflow": "AP_WRAP",
                    "effective_weight_bias_storage_bytes": 1167 * 2,
                    "normalization_applied_in": "PS before accelerator input",
                    "operations_left_in_software": ["filter selection/preprocessing", "normalization", "window upload", "UART output"],
                },
                "software_results": cnn_results,
            },
            "snn": {
                "architecture": {
                    "input_neurons": 12,
                    "hidden_neurons": 64,
                    "output_neurons": 5,
                    "hidden_neuron": "LIF, surrogate-gradient fast-sigmoid",
                    "hidden_leak_beta": 0.95,
                    "hidden_membrane_time_constant_steps": 1.0 / (1.0 - 0.95),
                    "hidden_membrane_time_constant_ms": 1.0 / (1.0 - 0.95) / FS_HZ * 1000.0,
                    "threshold": 1.0,
                    "reset": "subtract",
                    "output_neuron": "leaky integrator beta=0.98, no spike/reset",
                    "readout": "mean/sum class membrane over 208 time steps",
                },
                "optimizer": {"name": "Adam", "learning_rate": 2e-3},
                "loss": "CrossEntropyLoss",
                "batch_size": 32,
                "epochs": 40,
                "seed": 42,
                "model_selection": "maximum validation accuracy",
                "parameter_count": {
                    "trainable": 12 * 64 + 64 + 64 * 5 + 5,
                    "total": 12 * 64 + 64 + 64 * 5 + 5,
                    "method": "Linear 12x64 plus bias, then 64x5 plus bias",
                },
                "float32_parameter_storage_bytes": 1157 * 4,
                "hardware_export": {
                    "weights": "int16",
                    "biases": "int32",
                    "membranes": "int32",
                    "scores": "int64",
                    "beta_fractional_bits": 15,
                    "beta_hidden_q15": 31130,
                    "beta_output_q15": 32113,
                    "packed_spike_word_bits": 16,
                    "parameter_storage_bytes": 12 * 64 * 2 + 64 * 4 + 64 * 5 * 2 + 5 * 4,
                    "variant_weight_scales": {"raw": 8192, "fir": 16384, "iir": 16384},
                    "operation_count_convention": "one synaptic operation per incoming spike weight added; SynOps = input_spikes*64 + hidden_spikes*5",
                },
                "software_results": snn_results,
                "threshold_sweep": parse_threshold_sweep(),
            },
        },
        "software_comparison": {
            "identical_test_windows_per_condition": 206,
            "conditions": all_conditions,
            "ranking_by_software_accuracy": sorted(
                (
                    {
                        "model": model,
                        "filter": variant,
                        "accuracy": software[model][variant]["accuracy"],
                    }
                    for model in ("cnn", "snn")
                    for variant in VARIANTS
                ),
                key=lambda row: row["accuracy"],
                reverse=True,
            ),
            "notes": [
                "Both networks use the same 5000/206/206 examples, six channels, windows, filters and normalization. The SNN additionally encodes the windows as spikes.",
                "Training settings differ: the CNN trains for up to 200 epochs with early stopping after 30, the SNN for 40 epochs.",
            ],
        },
        "hardware": {
            "vivado_dfx_implementation": dfx,
            "vivado_external_implementation": external_vivado_implementation(),
            "hls": {
                "snn_current_packaged_ip": hls_snn,
                "cnn_external_vitis_projects": hls_cnn,
                "cnn_power": None,
            },
            "checked_in_uart_replay": {
                "test_windows_per_configuration": board_windows,
                "source": str(BOARD_RESULTS.relative_to(ROOT)),
                "results": board,
                "software_vs_board_note": "Both networks get the same filtered windows, exported by the training notebooks, and the board normalizes them. The software column is the floating-point model; the board runs the fixed-point one.",
                "snn_scores_valid": False,
                "snn_scores_note": "The network partition's AXI-Lite control port has 5 address bits (0x00-0x1f), but the SNN core stores its class scores at 0x40. The SNN logit columns therefore contain aliased control registers. Predictions are read from 0x1c and are valid.",
                "note": "The complete held-out test split was replayed on the PYNQ-Z2 for every configuration; the CSV contains predictions and logits/scores but no timestamps.",
            },
            "board_timing": board_timing(),
            "filter_resources": filter_costs(dfx),
            "network_core_utilization": network_core_utilization(),
            "verification_coverage": {
                "emulation_agreement": {
                    "date": "2026-12-26",
                    "cnn": {"windows": 618, "matching_predictions": 618, "windows_with_all_logits_equal": 618},
                    "snn": {"windows": 618, "matching_predictions": 618},
                    "method": "Offline comparison of results_208.csv with the ap_fixed CNN C++ model and an integer emulation of the SNN (exported train_SNN weights), both fed the inputs the board received. Entered manually; not recomputed by this script.",
                },
                "prediction_agreement": f"UART replay includes {board_windows} windows per configuration.",
                "numerical_deviation": "CNN C-simulation accuracy is left out: its testbench feeds unfiltered recordings with its own windowing to every variant.",
                "reset_handshake_buffer_boundary_malformed_sample_tests": [
                    "CNN return/logit argmax agreement is checked",
                    "SNN spike pointer readback is checked",
                    "binary upload rejects non-finite values",
                    "8 KiB spike buffer fit is compile-time asserted",
                    "dedicated missing/malformed-sample simulation evidence is not checked in",
                ],
            },
            "timing_boundaries": {
                "sensor_sampling_hz": 104.0,
                "current_training_window_duration_ms": 208.0 / FS_HZ * 1000.0,
                "live_prediction_trigger_rate_hz": 10.0,
                "live_cnn_ring_samples": LIVE_RING_SAMPLES,
                "live_cnn_ring_duration_ms": LIVE_RING_SAMPLES / FS_HZ * 1000.0,
                "acquisition_windowing_delay_measured": None,
                "transfer_time_measured": None,
                "preprocessing_time_measured": None,
                "output_overhead_measured": None,
                "drop_detection": "not measured; source does not record a dropped-sample counter",
            },
            "power_and_energy": {
                "measured": False,
                "tool_estimate": {
                    "source": "Vivado routed DFX implementation",
                    "by_configuration": {
                        f"{item['network']}": item["power_w"]
                        for item in dfx["configurations"].values()
                    },
                    "confidence": "Low",
                    "scope": "full PS7/PL routed design",
                },
                "idle_baseline": None,
                "energy_per_classification": None,
                "reason": "No measured power, idle baseline, or classification energy interval is available.",
            },
        },
        "dfx": {
            "supported": True,
            "network_partition_variants": ["CNN RAW", "CNN FIR", "CNN IIR", "SNN RAW", "SNN FIR", "SNN IIR"],
            "filter_partition_variants": ["RAW/NONE", "FIR", "IIR"],
            "partial_bitstreams": bitstream_summary(),
            "reconfiguration_sequence": [
                "wait for the previous accelerator idle/done indication",
                "assert network decoupling and hold reset for neural network swaps",
                "select DEV_CFG/PCAP",
                "transfer the partial bitstream",
                "wait for PCAP DONE or error flags",
                "release reset, settle, and release decoupling",
            ],
            "cnn_snn_switching_run_evidence": "On 2026-12-26 the board switched CNN RAW, SNN RAW, CNN RAW, SNN FIR, CNN FIR, SNN IIR, CNN IIR in one session over UART. After each switch, 10 of 10 replayed test windows gave the same prediction as the full replay. The log is UART_uploader/dfx_switch_log.txt.",
            "resource_sharing_benefit": "All six neural networks and all three filter alternatives can occupy shared reconfigurable partitions; whole-device placed utilization per configuration is listed under hardware.vivado_dfx_implementation.",
        },
        "electrical_engineering_pcb": {
            "applicable_project_artifact": False,
            "xc7s6_implementation": None,
            "integrated_imu_inference": None,
            "note": "Only the PYNQ-Z2/xc7z020 design is present. No XC7S6 PCB project, bitstream, resource report, or PCB live-result artifact is checked in.",
        },
        "report_requirement_coverage": requirement_coverage(),
        "project_artifacts": {
            "system_diagrams": sorted(
                str(path.relative_to(ROOT))
                for path in (ROOT / "vivado_main_blkdiagram").glob("*.pdf")
            ),
            "trained_cnn_models": sorted(
                str(path.relative_to(ROOT))
                for path in (ROOT / "train_CNN/models").glob("gesture_cnn_1d_*.keras")
            ),
            "trained_snn_models": sorted(
                str(path.relative_to(ROOT))
                for path in (ROOT / "train_SNN/models").glob("*.pt")
            ),
            "software_confusion_figures": sorted(
                str(path.relative_to(ROOT))
                for path in list((ROOT / "train_CNN/figures").glob("cm_*.png"))
                + list((ROOT / "train_SNN/figures").glob("cm_*.png"))
            ),
            "report_figures": [
                f"Summary/figures/{name}.png"
                for name in (
                    "software_confusion_matrices",
                    "board_confusion_matrices",
                    "software_confusion_matrices_large",
                    "board_confusion_matrices_large",
                    "accuracy_software_vs_board",
                    "f1_per_class_software",
                    "f1_per_class_board",
                    "training_curves",
                    "filter_traces",
                )
            ] + ["Summary/figures/system_overview.pdf"],
        },
    }


def main() -> None:
    summary = build_summary()
    OUTPUT.write_text(
        json.dumps(summary, indent=2, ensure_ascii=True, allow_nan=False) + "\n",
        encoding="utf-8",
    )
    print(f"Wrote {OUTPUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
