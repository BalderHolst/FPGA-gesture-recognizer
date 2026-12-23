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
EXTERNAL_VIVADO_ROOT = Path("/home/balder/Documents/assign3_vivado")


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
        history = read_json(ROOT / f"train_SNN/training/{variant}/history.json")
        val_accuracy = history["val_accuracy"]
        best_epoch = int(np.argmax(val_accuracy)) + 1
        results["snn"][variant].update(
            {
                "best_validation_accuracy": val_accuracy[best_epoch - 1],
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
            "validation_accuracy": row["val_acc"],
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
        "limitations": [
            "Gesture execution, physical sensor placement, start/end trigger, and participant identities are not documented in the checked-in artifacts.",
            "File timestamps show three recording dates but do not establish session boundaries or multiple users.",
            "No test user was reserved, so results support the tested recordings/sessions only, not new-user generalization.",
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


def filter_summary() -> dict:
    fir_b = signal.firwin(FIR_TAPS, CUTOFF_HZ, fs=FS_HZ)
    sos = signal.butter(IIR_ORDER, CUTOFF_HZ, btype="lowpass", fs=FS_HZ, output="sos")
    iir_b, iir_a = signal.sos2tf(sos)
    _, iir_group_delay = signal.group_delay((iir_b, iir_a), w=[1.0], fs=FS_HZ)
    frequencies = (1.0, 5.0, 8.0, 12.0, 25.0, 40.0)

    vhdl_b = np.array([4138, 8276, 4138]) / 2.0**16
    vhdl_a = np.array([1.0, -76958 / 2.0**16, 27974 / 2.0**16])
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
            "implementation_status": "FIR preprocessing exists in software and exported DFX bitstream artifacts; standalone fixed-point FIR source/resource report is not checked in.",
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
        "availability": {
            "measured_noise_attenuation": None,
            "measured_signal_distortion": None,
            "fixed_point_filter_test_vectors": None,
            "filter_specific_utilization_and_timing_reports": None,
            "note": "Frequency-response values above are filter-design calculations, not empirical raw/FIR/IIR trace measurements.",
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


def parse_cnn_csim(variant: str) -> dict | None:
    report_dir = (
        EXTERNAL_VITIS_ROOT / f"CNN_{variant.upper()}" / f"CNN_{variant.upper()}"
        / "hls/csim/report"
    )
    logs = sorted(report_dir.glob("*.log")) if report_dir.is_dir() else []
    for path in logs:
        text = path.read_text(encoding="utf-8", errors="replace")
        accuracy = re.search(r"Accuracy:\s+(\d+)/(\d+)\s+\(([0-9.]+)%\)", text)
        matrix_match = re.search(
            r"Confusion matrix .*:\s*\n((?:[ \t]*\d+(?:[ \t]+\d+){4}[ \t]*\n){5})",
            text,
        )
        if not accuracy or not matrix_match:
            continue
        matrix = [
            [int(item) for item in row.split()]
            for row in matrix_match.group(1).strip().splitlines()
        ]
        result = confusion_metrics(matrix)
        result.update(
            {
                "csim_errors": 0 if "CSIM finish" in text else None,
                "source_log": str(path),
            }
        )
        return result
    return None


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
            "input_window_samples": input_trip_count // 3,
            "utilization": {
                "bram_percent_of_device": resource_values["bram_18k"] / 280.0 * 100.0,
                "dsp_percent_of_device": resource_values["dsp"] / 220.0 * 100.0,
                "ff_percent_of_device": resource_values["ff"] / 106400.0 * 100.0,
                "lut_percent_of_device": resource_values["lut"] / 53200.0 * 100.0,
            },
            "csim": parse_cnn_csim(variant),
            "source_rtl_metadata": str(path),
            "source_report": str(report_path),
            "source_note": "Aggregate resource counts are read from the top-level csynth.rpt row; CORE_GENERATION_INFO omits the 19 DSP count.",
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


def board_replay_results() -> dict:
    groups = defaultdict(list)
    with (ROOT / "UART_uploader/results.csv").open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            groups[(row["network"].lower(), row["filter"].lower())].append(row)
    output = {}
    for (model, variant), rows in sorted(groups.items()):
        matrix = [[0 for _ in CLASSES] for _ in CLASSES]
        for row in rows:
            matrix[int(row["expected_index"])][int(row["predicted_index"])] += 1
        output[f"{model}_{variant}"] = confusion_metrics(matrix)
    return output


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


def build_summary() -> dict:
    software = parse_software_results()
    hls_snn = parse_hls_snn_resources()
    hls_cnn = parse_hls_cnn_resources()
    board = board_replay_results()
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
        "metadata": {
            "title": "FPGA gesture recognizer report data",
            "generated_at_utc": datetime.now(timezone.utc).isoformat(),
            "repository": "BalderHolst/FPGA-gesture-recognizer",
            "git_commit": git_value("rev-parse", "HEAD"),
            "git_commit_date": git_value("log", "-1", "--format=%cI"),
            "requirements_source": "project-description.pdf",
            "generation_script": "Summary/generate_summary.py",
            "scope": "Checked-in repository, exported Vitis HLS IP, DFX artifacts, Vivado block-design source, and the external assign3_vitis CNN HLS projects.",
            "external_vitis_project": str(EXTERNAL_VITIS_ROOT),
            "external_vivado_project": str(EXTERNAL_VIVADO_ROOT),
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
            "overlap": "one window per recording in the training/evaluation pipeline; live path uses a rolling 350-sample ring with 10 Hz evaluation",
            "common_filters": ["raw", "FIR 31 tap at 8 Hz", "IIR Butterworth order 2 at 8 Hz"],
            "cnn": {
                "channels": ["ACC_X", "ACC_Y", "GYRO_Y"],
                "window_selection": "most-active 208-sample window by summed absolute first difference",
                "short_recording_padding": "repeat first sample on the left",
                "normalization": "channel-wise mean/std fitted only on valid training samples",
                "input_shape": [208, 3],
                "normalization_by_variant": {
                    variant: {
                        "mean": [-45.6175117, -735.777527, 67.0879364]
                        if variant == "raw"
                        else (
                            [-48.8551025, -731.145569, 63.5650101]
                            if variant == "fir"
                            else [-49.1716537, -734.349243, 64.8826141]
                        ),
                        "std": [2840.04077, 2109.14575, 3346.86816]
                        if variant == "raw"
                        else (
                            [2772.53296, 2081.18921, 3145.53418]
                            if variant == "fir"
                            else [2794.10205, 2096.56958, 3209.15601]
                        ),
                    }
                    for variant in VARIANTS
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
                "input_shape": [208, 3],
                "optimizer": {"name": "Adam", "learning_rate": 1e-3},
                "loss": "SparseCategoricalCrossentropy(from_logits=True)",
                "batch_size": 32,
                "maximum_epochs": 200,
                "early_stopping": {"monitor": "validation accuracy", "patience": 30, "restore_best_weights": True},
                "seed": 42,
                "class_weighting": "inverse class frequency",
                "parameter_count": {
                    "trainable": 1065,
                    "non_trainable": 36,
                    "total": 1101,
                    "method": "Keras 1D CNN: two BatchNorm layers add 16 and 20 trainable gamma/beta parameters and 16 and 20 non-trainable moving-statistic parameters",
                },
                "float32_parameter_storage_bytes": 1101 * 4,
                "hardware_export": {
                    "effective_fused_parameter_count": 1047,
                    "data_format": "ap_fixed<16,8>",
                    "accumulator_format": "ap_fixed<20,12>",
                    "rounding": "AP_RND",
                    "data_saturation": "AP_SAT",
                    "accumulator_overflow": "AP_WRAP",
                    "effective_weight_bias_storage_bytes": 1047 * 2,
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
                "All current notebook configurations use the same 5000/206/206 example split, but CNN uses three channels and an activity-window algorithm while SNN uses six channels and centered/spike-encoded windows.",
                "Accuracy alone therefore compares model+channel+window preprocessing choices, not CNN and SNN architectures in isolation.",
            ],
        },
        "hardware": {
            "vivado_external_implementation": external_vivado_implementation(),
            "hls": {
                "snn_current_packaged_ip": hls_snn,
                "cnn_external_vitis_projects": hls_cnn,
                "cnn_power": None,
            },
            "checked_in_uart_replay": {
                "test_windows_per_configuration": 25,
                "results": board,
                "timing_measurements": None,
                "note": "Five recordings per class were replayed; the checked-in CSV contains predictions and logits/scores but no timestamps.",
            },
            "filter_resources": {
                "fir": None,
                "iir": None,
                "reason": "No FIR/IIR implementation utilization report is checked in; filter DFX partial bitstreams are present.",
            },
            "verification_coverage": {
                "prediction_agreement": "UART replay includes 25 windows per configuration.",
                "numerical_deviation": "CNN Vitis C-simulation accuracy and confusion matrices are available.",
                "reset_handshake_buffer_boundary_malformed_sample_tests": [
                    "CNN return/logit argmax agreement is checked",
                    "SNN spike pointer readback and score reads are checked",
                    "binary upload rejects non-finite values",
                    "8 KiB spike buffer fit is compile-time asserted",
                    "dedicated missing/malformed-sample simulation evidence is not checked in",
                ],
            },
            "timing_boundaries": {
                "sensor_sampling_hz": 104.0,
                "current_training_window_duration_ms": 208.0 / FS_HZ * 1000.0,
                "live_prediction_trigger_rate_hz": 10.0,
                "live_cnn_ring_samples": 350,
                "live_cnn_ring_duration_ms": 350.0 / FS_HZ * 1000.0,
                "acquisition_windowing_delay_measured": None,
                "transfer_time_measured": None,
                "preprocessing_time_measured": None,
                "output_overhead_measured": None,
                "drop_detection": "not measured; source does not record a dropped-sample counter",
            },
            "power_and_energy": {
                "measured": False,
                "tool_estimate": {
                    "source": "Vivado routed implementation",
                    "total_on_chip_w": 1.413,
                    "dynamic_w": 1.275,
                    "static_w": 0.138,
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
                "flush D-cache and transfer the partial bitstream",
                "wait for PCAP DONE or error flags",
                "release reset, settle, and release decoupling",
            ],
            "buffering_behavior": "A switching application command stops outstanding inference; uninterrupted live acquisition across a swap is not demonstrated and no deterministic sample-discard count is logged.",
            "measured_reconfiguration_time_ms": None,
            "total_inference_downtime_ms": None,
            "cnn_snn_switching_run_evidence": None,
            "resource_sharing_benefit": "All six neural networks and all three filter alternatives can occupy shared reconfigurable partitions; exact placed utilization and saved static resource totals are unavailable.",
        },
        "electrical_engineering_pcb": {
            "applicable_project_artifact": False,
            "xc7s6_implementation": None,
            "integrated_imu_inference": None,
            "note": "Only the PYNQ-Z2/xc7z020 design is present. No XC7S6 PCB project, bitstream, resource report, or PCB live-result artifact is checked in.",
        },
        "report_requirement_coverage": {
            "six_software_configurations": "available",
            "per_class_precision_recall_confusion": "available for software and 25-window UART replay",
            "idle_performance": "available in each confusion matrix and precision/recall data",
            "filter_design_and_coefficients": "available",
            "filter_delay": "available as design delay",
            "filter_measured_attenuation_and_distortion": "not available",
            "model_size_and_precision": "available",
            "snn_spike_activity_and_tradeoff": "available",
            "hardware_prediction_agreement": "partially available: SNN documented; CNN not measured",
            "cnn_hardware_resources_and_latency": "available for external CNN_RAW, CNN_FIR, and CNN_IIR Vitis HLS projects",
            "vivado_static_implementation_utilization_timing_power": "available for external block_RAM project",
            "snn_hardware_resources_and_latency": "available from packaged IP",
            "dfx_bitstream_sizes": "available",
            "dfx_reconfiguration_and_downtime": "not available",
            "power_and_energy": "not available",
            "timing_breakdown_and_dropped_sample_check": "not available",
            "system_block_diagrams": "PDF exports are present under vivado_main_blkdiagram",
            "video_link": None,
            "xc7s6_pcb_additional_requirement": "not available",
        },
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
            "board_confusion_figure": "UART_uploader/fpga_confusion_matrices.png",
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
