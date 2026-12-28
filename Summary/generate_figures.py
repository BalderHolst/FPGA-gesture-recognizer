#!/usr/bin/env python3
"""Draw the report's accuracy figures in Summary/figures from summary.json.

Colour convention for every plot in the Summary:
  blue   = software models (Keras for the CNNs, snnTorch for the SNNs)
  purple = measured on the board
Filter traces use grey, orange and green, because they belong to neither.
"""

from __future__ import annotations

import json
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import LinearSegmentedColormap
from scipy import signal


HERE = Path(__file__).resolve().parent
FIGURES = HERE / "figures"
MODELS = ("cnn", "snn")
VARIANTS = ("raw", "fir", "iir")
INK, MUTED, GRID = "#191919", "#666666", "#e7e7e7"
SOFTWARE, BOARD = "#257de0", "#7b2fbe"
SOFTWARE_LABEL = "Software (CNN: Keras, SNN: snnTorch)"
BOARD_LABEL = "Board (PYNQ-Z2)"
SOFTWARE_MAP = LinearSegmentedColormap.from_list(
    "software", ["#ffffff", "#cce3fd", "#6aabf1", SOFTWARE, "#0e3d7e"]
)
BOARD_MAP = LinearSegmentedColormap.from_list(
    "board", ["#ffffff", "#ead9f8", "#b583e0", BOARD, "#3f1068"]
)

plt.rcParams.update(
    {
        "font.size": 10,
        "text.color": INK,
        "axes.labelcolor": MUTED,
        "xtick.color": MUTED,
        "ytick.color": MUTED,
        "axes.edgecolor": "#c2c2c2",
    }
)


def heatmap(axis, values, columns, rows, text, limits, cmap):
    axis.imshow(values, cmap=cmap, vmin=limits[0], vmax=limits[1], aspect="auto")
    middle = (limits[0] + limits[1]) / 2
    for row, column in np.ndindex(values.shape):
        axis.text(
            column, row, text(row, column), ha="center", va="center",
            color="white" if values[row, column] > middle else INK,
        )
    axis.set_xticks(range(len(columns)), columns)
    axis.set_yticks(range(len(rows)), rows)
    axis.set_xticks(np.arange(len(columns) + 1) - 0.5, minor=True)
    axis.set_yticks(np.arange(len(rows) + 1) - 0.5, minor=True)
    axis.grid(which="minor", color="white", linewidth=2)
    axis.tick_params(which="both", length=0)
    for spine in axis.spines.values():
        spine.set_visible(False)


def save(figure, name: str) -> None:
    figure.savefig(FIGURES / f"{name}.png", dpi=200, facecolor="white")
    plt.close(figure)
    print(f"Wrote Summary/figures/{name}.png")


def confusion_figure(results: dict, title: str, cmap, name: str) -> None:
    """One column per model, one row per filter, sized for half the page width.

    Cells show counts; shading is the share of the true class.
    """
    figure, axes = plt.subplots(
        3, 2, figsize=(4.4, 5.9), layout="constrained", sharex=True, sharey=True
    )
    for row, variant in enumerate(VARIANTS):
        for column, model in enumerate(MODELS):
            axis = axes[row, column]
            item = results[f"{model}_{variant}"]
            matrix = np.array(item["confusion_matrix"])
            classes = item["class_order"]
            heatmap(
                axis, matrix / matrix.sum(axis=1, keepdims=True), classes, classes,
                lambda true, predicted: str(matrix[true, predicted]), (0, 1), cmap,
            )
            axis.set_title(
                f"{model.upper()} {variant.upper()} ({100 * item['accuracy']:.1f}%)",
                fontsize=10, fontweight="bold",
            )
            axis.tick_params(labelsize=8.5)
            axis.tick_params(axis="x", rotation=35)
    figure.supxlabel("Predicted class", fontsize=9.5, color=MUTED)
    figure.supylabel("True class", fontsize=9.5, color=MUTED)
    figure.suptitle(title, fontsize=11, fontweight="bold")
    figure.savefig(FIGURES / f"{name}.png", dpi=300, facecolor="white")
    plt.close(figure)
    print(f"Wrote Summary/figures/{name}.png")


def large_confusion_figure(results: dict, title: str, cmap, name: str) -> None:
    """Full-width version of confusion_figure. The report does not use it."""
    figure, axes = plt.subplots(2, 3, figsize=(11, 7.6), layout="constrained")
    for axis, (model, variant) in zip(
        axes.flat, [(m, v) for m in MODELS for v in VARIANTS]
    ):
        item = results[f"{model}_{variant}"]
        matrix = np.array(item["confusion_matrix"])
        classes = item["class_order"]
        heatmap(
            axis, matrix / matrix.sum(axis=1, keepdims=True), classes, classes,
            lambda row, column: str(matrix[row, column]), (0, 1), cmap,
        )
        axis.set_title(
            f"{model.upper()} {variant.upper()}: {item['correct']}/{item['total']} "
            f"({100 * item['accuracy']:.1f}%)",
            fontsize=11, fontweight="bold",
        )
        axis.tick_params(labelsize=9)
    for axis in axes[-1]:
        axis.set_xlabel("Predicted class")
    for axis in axes[:, 0]:
        axis.set_ylabel("True class")
    figure.suptitle(title, fontsize=14, fontweight="bold")
    save(figure, name)


def accuracy_figure(software: dict, board: dict) -> None:
    keys = [f"{m}_{v}" for m in MODELS for v in VARIANTS]
    positions = np.arange(len(keys))
    figure, axis = plt.subplots(figsize=(9, 3.6), layout="constrained")
    for offset, results, color, label in (
        (-0.19, software, SOFTWARE, SOFTWARE_LABEL),
        (0.19, board, BOARD, BOARD_LABEL),
    ):
        values = [100 * results[key]["accuracy"] for key in keys]
        axis.bar(positions + offset, values, 0.34, color=color, label=label)
        for position, value in zip(positions + offset, values):
            axis.text(position, value + 1.5, f"{value:.1f}", ha="center", fontsize=9)
    axis.set_xticks(positions, [key.upper().replace("_", " ") for key in keys])
    axis.set_ylim(0, 108)
    axis.set_yticks(range(0, 101, 25))
    axis.set_ylabel("Test accuracy (%)")
    axis.grid(axis="y", color=GRID, linewidth=0.8)
    axis.set_axisbelow(True)
    axis.tick_params(length=0)
    for side in ("top", "right", "left"):
        axis.spines[side].set_visible(False)
    figure.suptitle("Test accuracy: software and board", fontsize=13, fontweight="bold")
    figure.legend(loc="outside lower center", ncols=2, frameon=False)
    save(figure, "accuracy_software_vs_board")


def f1_values(results: dict) -> tuple[list[str], list[str], np.ndarray]:
    keys = [f"{m}_{v}" for m in MODELS for v in VARIANTS]
    classes = results[keys[0]]["class_order"]
    return keys, classes, np.array(
        [[results[k]["per_class"][c]["f1"] for c in classes] for k in keys]
    )


def f1_figure(results: dict, low: float, title: str, cmap, name: str) -> None:
    keys, classes, values = f1_values(results)
    figure, axis = plt.subplots(figsize=(7, 3.4), layout="constrained")
    heatmap(
        axis, values, classes, [key.upper().replace("_", " ") for key in keys],
        lambda row, column: f"{values[row, column]:.3f}", (low, 1.0), cmap,
    )
    axis.set_title(title, fontsize=13, fontweight="bold", pad=10)
    save(figure, name)


def training_figure() -> None:
    figure, axes = plt.subplots(2, 3, figsize=(11, 5.6), layout="constrained", sharey="row")
    for row, model in enumerate(MODELS):
        for axis, variant in zip(axes[row], VARIANTS):
            path = HERE.parent / f"train_{model.upper()}/training/{variant}/history.json"
            history = json.loads(path.read_text(encoding="utf-8"))
            train = history["loss" if model == "cnn" else "train_loss"]
            epochs = np.arange(1, len(train) + 1)
            best = int(np.argmax(history["val_accuracy"])) + 1
            axis.plot(epochs, train, color="#84b9f3", linewidth=2, label="Training loss")
            axis.plot(epochs, history["val_loss"], color="#0f4a96", linewidth=2, label="Validation loss")
            axis.axvline(best, color="#d62728", linewidth=1.8, linestyle=":", label="Best validation accuracy")
            axis.set_title(f"{model.upper()} {variant.upper()} (best epoch {best})", fontsize=11, fontweight="bold")
            axis.set_ylim(bottom=0)
            axis.grid(color=GRID, linewidth=0.8)
            for side in ("top", "right"):
                axis.spines[side].set_visible(False)
        axes[row, 0].set_ylabel("Loss")
    for axis in axes[1]:
        axis.set_xlabel("Epoch")
    figure.suptitle("Training curves: Keras (CNN) and snnTorch (SNN)", fontsize=13, fontweight="bold")
    figure.legend(*axes[0, 0].get_legend_handles_labels(), loc="outside lower center", ncols=3, frameon=False)
    save(figure, "training_curves")


def pole_zero_figure(iir: dict) -> None:
    """Pole-zero plot of the floating-point IIR design."""
    zeros = np.roots(iir["transfer_function_b"])
    poles = np.array([p["real"] + 1j * p["imaginary"] for p in iir["poles"]])

    figure, axis = plt.subplots(figsize=(4.6, 4.6), layout="constrained")
    circle = plt.Circle((0, 0), 1, fill=False, linestyle=":", color=MUTED, linewidth=1)
    axis.add_patch(circle)
    axis.axhline(0, color=MUTED, linewidth=1, zorder=0)
    axis.axvline(0, color=MUTED, linewidth=1, zorder=0)

    axis.scatter(
        zeros.real, zeros.imag, marker="o", s=130, facecolors="none",
        edgecolors="#008a6e", linewidths=2, label="Zero", zorder=3,
    )
    axis.scatter(
        poles.real, poles.imag, marker="x", s=130, color="#008a6e", linewidths=2,
        label="Pole", zorder=3,
    )
    # The two zeros coincide at z = -1; annotate the multiplicity.
    axis.annotate(
        "2", (zeros.real[0], zeros.imag[0]), textcoords="offset points", xytext=(10, 6),
        fontsize=11, color="#008a6e",
    )

    axis.set_xlim(-1.3, 1.3)
    axis.set_ylim(-1.3, 1.3)
    axis.set_aspect("equal")
    axis.set_xlabel("Real part")
    axis.set_ylabel("Imaginary part")
    axis.grid(color=GRID, linewidth=0.8)
    axis.set_axisbelow(True)
    for side in ("top", "right", "bottom", "left"):
        axis.spines[side].set_visible(False)
    axis.set_title("IIR pole-zero plot", fontsize=13, fontweight="bold")
    axis.legend(loc="upper left", frameon=False, fontsize=9.5)
    save(figure, "iir_pole_zero")


def trace_figure() -> None:
    path = sorted((HERE.parent / "Data_augment/data_split/val/square").glob("*.csv"))[0]
    header = path.open(encoding="utf-8").readline().strip().split(",")
    data = np.loadtxt(path, delimiter=",", skiprows=1)[:, [header.index("ACC_X"), header.index("GYRO_Y")]]
    data = data[np.r_[True, np.any(data[1:] != data[:-1], axis=1)]]
    time = np.arange(len(data)) / 104.0
    fir = signal.lfilter(signal.firwin(31, 8.0, fs=104.0), 1.0, data, axis=0)
    iir = signal.sosfilt(signal.butter(2, 8.0, fs=104.0, output="sos"), data, axis=0)
    figure, axes = plt.subplots(2, 1, figsize=(10, 5.2), layout="constrained", sharex=True)
    for column, (axis, name) in enumerate(zip(axes, ("ACC_X", "GYRO_Y"))):
        axis.plot(time, data[:, column], color="#a8a8a8", linewidth=1.5, label="Raw")
        axis.plot(time, fir[:, column], color="#f47230", linewidth=2, label="FIR (144 ms delay)")
        axis.plot(time, iir[:, column], color="#008a6e", linewidth=2, label="IIR (28 ms delay)")
        axis.set_ylabel(f"{name} (counts)")
        axis.grid(color=GRID, linewidth=0.8)
        for side in ("top", "right"):
            axis.spines[side].set_visible(False)
    axes[1].set_xlabel("Time (s)")
    figure.suptitle("One square gesture: raw, FIR and IIR", fontsize=13, fontweight="bold")
    figure.legend(*axes[0].get_legend_handles_labels(), loc="outside lower center", ncols=3, frameon=False)
    save(figure, "filter_traces")


def main() -> None:
    report = json.loads((HERE / "summary.json").read_text(encoding="utf-8"))
    FIGURES.mkdir(exist_ok=True)
    software = {
        f"{row['model']}_{row['filter']}".lower(): row
        for row in report["software_comparison"]["conditions"]
    }
    replay = report["hardware"]["checked_in_uart_replay"]
    board = replay["results"]
    confusion_figure(software, SOFTWARE_LABEL, SOFTWARE_MAP, "software_confusion_matrices")
    confusion_figure(board, BOARD_LABEL, BOARD_MAP, "board_confusion_matrices")
    large_confusion_figure(software, f"Confusion matrices: {SOFTWARE_LABEL}", SOFTWARE_MAP, "software_confusion_matrices_large")
    large_confusion_figure(board, f"Confusion matrices: {BOARD_LABEL}", BOARD_MAP, "board_confusion_matrices_large")
    accuracy_figure(software, board)
    # Both F1 figures share one colour scale so they can be compared directly.
    lowest = min(f1_values(software)[2].min(), f1_values(board)[2].min())
    low = np.floor(lowest * 10) / 10
    f1_figure(software, low, f"F1 per class: {SOFTWARE_LABEL}", SOFTWARE_MAP, "f1_per_class_software")
    training_figure()
    trace_figure()
    pole_zero_figure(report["filters"]["iir"])
    f1_figure(board, low, f"F1 per class: {BOARD_LABEL}", BOARD_MAP, "f1_per_class_board")


if __name__ == "__main__":
    main()
