#!/usr/bin/env python3
"""Plot FPGA-collected CNN and SNN confusion matrices from UART results."""

from __future__ import annotations

import argparse
import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import LinearSegmentedColormap


ROOT = Path(__file__).resolve().parent
DEFAULT_RESULTS_PATH = ROOT / "results.csv"
DEFAULT_OUTPUT_PATH = ROOT / "fpga_confusion_matrices.png"
CLASS_NAMES = ("circle", "square", "triangle", "stroke", "idle")
NETWORK_NAMES = ("CNN", "SNN")
FILTER_NAMES = ("RAW", "FIR", "IIR")


def load_confusion_matrices(
    results_path: Path,
) -> dict[tuple[str, str], np.ndarray]:
    matrices: dict[tuple[str, str], np.ndarray] = {}

    with results_path.open(newline="", encoding="utf-8") as results_file:
        reader = csv.DictReader(results_file)
        has_filter = "filter" in (reader.fieldnames or ())
        required = {
            "network",
            "expected_index",
            "predicted_index",
        }
        missing = required - set(reader.fieldnames or ())
        if missing:
            raise ValueError(
                f"{results_path} is missing columns: {', '.join(sorted(missing))}"
            )

        for line_number, row in enumerate(reader, start=2):
            network_value = row["network"].strip().upper()
            if has_filter:
                network = network_value
                network_filter = row["filter"].strip().upper()
            else:
                network = "CNN"
                network_filter = network_value
            if network not in NETWORK_NAMES or network_filter not in FILTER_NAMES:
                raise ValueError(
                    f"{results_path}:{line_number}: unknown configuration "
                    f"{network} {network_filter}"
                )
            config = (network, network_filter)
            matrix = matrices.setdefault(
                config,
                np.zeros((len(CLASS_NAMES), len(CLASS_NAMES)), dtype=int),
            )
            try:
                expected = int(row["expected_index"])
                predicted = int(row["predicted_index"])
            except ValueError as error:
                raise ValueError(
                    f"{results_path}:{line_number}: invalid class index"
                ) from error
            if not (
                0 <= expected < len(CLASS_NAMES)
                and 0 <= predicted < len(CLASS_NAMES)
            ):
                raise ValueError(
                    f"{results_path}:{line_number}: class index out of range"
                )
            matrix[expected, predicted] += 1

    if not matrices:
        raise ValueError(f"{results_path} contains no results")
    return matrices


def plot_confusion_matrices(
    matrices: dict[tuple[str, str], np.ndarray],
    output_path: Path,
) -> None:
    pink_cmap = LinearSegmentedColormap.from_list(
        "fpga_pink",
        ["#fff4f8", "#f8b4ca", "#cc3d78", "#65163e"],
    )
    configs = list(matrices)
    column_count = min(3, len(configs))
    row_count = (len(configs) + column_count - 1) // column_count
    figure, axes = plt.subplots(
        row_count,
        column_count,
        figsize=(6 * column_count, 5.8 * row_count),
        constrained_layout=True,
    )
    axes = np.atleast_1d(axes).ravel()

    for axis, (network, network_filter) in zip(axes, configs):
        matrix = matrices[(network, network_filter)]
        image = axis.imshow(matrix, cmap=pink_cmap, vmin=0)
        correct = int(np.trace(matrix))
        total = int(matrix.sum())
        accuracy = 100.0 * correct / total

        for row in range(len(CLASS_NAMES)):
            for column in range(len(CLASS_NAMES)):
                count = matrix[row, column]
                text_color = "#2b071a" if image.norm(count) < 0.48 else "white"
                axis.text(
                    column,
                    row,
                    str(count),
                    ha="center",
                    va="center",
                    color=text_color,
                    fontsize=10,
                    fontweight="bold" if row == column else "normal",
                )

        axis.set_title(
            f"{network} {network_filter}\n"
            f"Accuracy: {correct}/{total} ({accuracy:.2f}%)",
            fontsize=13,
            fontweight="bold",
            color="#65163e",
        )
        axis.set_xticks(range(len(CLASS_NAMES)), CLASS_NAMES, rotation=35)
        axis.set_yticks(range(len(CLASS_NAMES)), CLASS_NAMES)
        axis.set_xlabel("Predicted class")
        axis.set_ylabel("True class")
        axis.grid(False)

    for axis in axes[len(configs):]:
        axis.set_visible(False)

    figure.suptitle(
        "Gesture recognition — FPGA hardware results",
        fontsize=17,
        fontweight="bold",
        color="#4d1231",
    )
    output_path.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(output_path, dpi=180, facecolor="white")
    plt.close(figure)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--results",
        type=Path,
        default=DEFAULT_RESULTS_PATH,
        help="CSV generated by run_test_data.py",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=DEFAULT_OUTPUT_PATH,
        help="output image path",
    )
    args = parser.parse_args()

    try:
        matrices = load_confusion_matrices(args.results)
        plot_confusion_matrices(matrices, args.output)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(f"Saved FPGA confusion matrices to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
