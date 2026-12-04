"""Tune FIR tap count for the filtered gesture CNN."""

from __future__ import annotations

import argparse
import csv
import os
import random
import sys
from pathlib import Path

os.environ["CUDA_VISIBLE_DEVICES"] = "-1"

import numpy as np
import tensorflow as tf

SEED = 42
SAMPLE_COUNT = 350
SAMPLING_RATE_HZ = 104.0
CHANNELS = ("ACC_X", "ACC_Y", "GYRO_Y")
GESTURES = ("circle", "square", "triangle", "stroke", "idle")
FIR_TAP_CANDIDATES = (9, 15, 21, 31, 41, 51)
MAX_EPOCHS = 200
PATIENCE = 30
BATCH_SIZE = 32


def find_workspace_root() -> Path:
    script_dir = Path(__file__).resolve().parent
    for path in (script_dir, *script_dir.parents):
        if (path / "Data_augment" / "data_split").is_dir():
            return path
    raise FileNotFoundError("Could not find Data_augment/data_split from this script")


WORKSPACE_ROOT = find_workspace_root()
if str(WORKSPACE_ROOT) not in sys.path:
    sys.path.insert(0, str(WORKSPACE_ROOT))

from Filters import apply_fir_lowpass  # noqa: E402
from train_CNN.config import CUTOFF_HZ  # noqa: E402
from train_CNN.model import build_gesture_cnn  # noqa: E402


def load_recording(path: Path) -> np.ndarray:
    rows = []
    with path.open(newline="", encoding="utf-8") as csv_file:
        reader = csv.DictReader(csv_file)
        missing = set(CHANNELS) - set(reader.fieldnames or ())
        if missing:
            raise ValueError(f"{path} is missing columns: {sorted(missing)}")
        for line_number, row in enumerate(reader, start=2):
            try:
                sample = [float(row[channel]) for channel in CHANNELS]
            except (TypeError, ValueError) as error:
                raise ValueError(
                    f"Invalid sensor data in {path}:{line_number}"
                ) from error
            if not np.isfinite(sample).all():
                raise ValueError(f"Non-finite sensor data in {path}:{line_number}")
            rows.append(sample)

    if not rows:
        raise ValueError(f"No samples found in {path}")
    return np.asarray(rows, dtype=np.float32)


def prepare_recording(samples: np.ndarray) -> tuple[np.ndarray, int]:
    valid_length = min(len(samples), SAMPLE_COUNT)
    if len(samples) > SAMPLE_COUNT:
        movement = np.abs(np.diff(samples, axis=0)).sum(axis=1)
        window_width = SAMPLE_COUNT - 1
        cumulative_movement = np.concatenate(
            ([0.0], np.cumsum(movement, dtype=np.float64))
        )
        window_activity = (
            cumulative_movement[window_width:] - cumulative_movement[:-window_width]
        )
        start = int(np.argmax(window_activity))
        samples = samples[start : start + SAMPLE_COUNT]

    padding = SAMPLE_COUNT - len(samples)
    if padding:
        samples = np.concatenate(
            (np.repeat(samples[:1], padding, axis=0), samples), axis=0
        )
    return samples.T.astype(np.float32, copy=False), valid_length


def load_split(split_name: str) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    split_dir = WORKSPACE_ROOT / "Data_augment" / "data_split" / split_name
    if not split_dir.is_dir():
        raise FileNotFoundError(f"Missing data split directory: {split_dir}")

    recordings = []
    labels = []
    valid_lengths = []
    for label, gesture in enumerate(GESTURES):
        files = sorted((split_dir / gesture).glob("*.csv"))
        if not files:
            raise ValueError(
                f"No {split_name} recordings found for gesture {gesture!r}"
            )
        for recording_path in files:
            recording, valid_length = prepare_recording(
                load_recording(recording_path)
            )
            recordings.append(recording)
            labels.append(label)
            valid_lengths.append(valid_length)

    return (
        np.stack(recordings),
        np.asarray(labels, dtype=np.int32),
        np.asarray(valid_lengths, dtype=np.int32),
    )


def filter_samples(raw_samples: np.ndarray, num_taps: int) -> np.ndarray:
    return apply_fir_lowpass(
        raw_samples,
        SAMPLING_RATE_HZ,
        cutoff_hz=CUTOFF_HZ,
        num_taps=num_taps,
        axis=2,
    ).astype(np.float32)


def fit_normalization(
    filtered_train: np.ndarray, train_lengths: np.ndarray
) -> tuple[np.ndarray, np.ndarray]:
    valid_training_samples = np.concatenate(
        [
            recording[:, SAMPLE_COUNT - int(length) :]
            for recording, length in zip(filtered_train, train_lengths)
        ],
        axis=1,
    )
    mean = valid_training_samples.mean(axis=1).astype(np.float32)
    std = valid_training_samples.std(axis=1).astype(np.float32)
    std[std < 1e-6] = 1.0
    return mean, std


def normalize(filtered: np.ndarray, mean: np.ndarray, std: np.ndarray) -> np.ndarray:
    channels_last = np.transpose(filtered, (0, 2, 1))
    return ((channels_last - mean) / std).astype(np.float32)


def make_class_weights(labels: np.ndarray) -> dict[int, float]:
    counts = np.bincount(labels, minlength=len(GESTURES))
    return {
        index: float(len(labels) / (len(GESTURES) * max(count, 1)))
        for index, count in enumerate(counts)
    }


def run_tuning(tap_candidates: tuple[int, ...]) -> None:
    random.seed(SEED)
    np.random.seed(SEED)
    tf.keras.utils.set_random_seed(SEED)

    train_raw, y_train, train_lengths = load_split("train")
    validation_raw, y_validation, _ = load_split("val")
    candidate_raw = np.concatenate((train_raw, validation_raw), axis=0)
    candidates = []

    for num_taps in tap_candidates:
        print(f"\nTraining FIR model with {num_taps} taps")
        filtered = filter_samples(candidate_raw, num_taps)
        mean, std = fit_normalization(filtered[: len(y_train)], train_lengths)
        X_all = normalize(filtered, mean, std)
        X_train = X_all[: len(y_train)]
        X_validation = X_all[len(y_train) :]

        tf.keras.utils.set_random_seed(SEED)
        model = build_gesture_cnn(
            input_shape=(SAMPLE_COUNT, len(CHANNELS)),
            num_classes=len(GESTURES),
        )
        model.fit(
            X_train,
            y_train,
            validation_data=(X_validation, y_validation),
            class_weight=make_class_weights(y_train),
            epochs=MAX_EPOCHS,
            batch_size=BATCH_SIZE,
            callbacks=[
                tf.keras.callbacks.EarlyStopping(
                    monitor="val_accuracy",
                    mode="max",
                    patience=PATIENCE,
                    restore_best_weights=True,
                )
            ],
            verbose=2,
        )
        validation_loss, validation_accuracy = model.evaluate(
            X_validation, y_validation, verbose=0
        )
        print(
            f"{num_taps} taps: validation accuracy {validation_accuracy:.1%}, "
            f"loss {validation_loss:.4f}"
        )
        candidates.append(
            (num_taps, model, float(validation_accuracy), mean, std)
        )
        del X_all, X_train, X_validation, filtered

    best_taps, best_model, best_accuracy, mean, std = max(
        candidates, key=lambda candidate: candidate[2]
    )
    print(
        f"\nBest FIR tap count by validation accuracy: "
        f"{best_taps} ({best_accuracy:.1%})"
    )

    test_raw, y_test, _ = load_split("test")
    X_test = normalize(filter_samples(test_raw, best_taps), mean, std)
    test_loss, test_accuracy = best_model.evaluate(X_test, y_test, verbose=0)
    predicted = np.argmax(best_model.predict(X_test, verbose=0), axis=1)
    confusion = tf.math.confusion_matrix(
        y_test, predicted, num_classes=len(GESTURES)
    ).numpy()

    model_dir = WORKSPACE_ROOT / "train_CNN" / "models"
    model_dir.mkdir(parents=True, exist_ok=True)
    model_path = model_dir / f"gesture_cnn_1d_fir_8hz_tuned_{best_taps}taps.keras"
    normalization_path = (
        model_dir
        / f"gesture_cnn_1d_fir_8hz_tuned_{best_taps}taps_normalization.npz"
    )
    best_model.save(model_path)
    np.savez(
        normalization_path,
        channel_names=np.asarray(CHANNELS),
        mean=mean,
        std=std,
        sampling_rate_hz=SAMPLING_RATE_HZ,
        cutoff_hz=CUTOFF_HZ,
        num_taps=best_taps,
    )

    print(f"Test accuracy: {test_accuracy:.1%}; test loss: {test_loss:.4f}")
    print(f"Saved model: {model_path}")
    print(f"Saved normalization: {normalization_path}")
    print("Confusion matrix (rows=true, columns=predicted):")
    print("true\\pred " + " ".join(f"{gesture:>9}" for gesture in GESTURES))
    for gesture, row in zip(GESTURES, confusion):
        print(f"{gesture:>9} " + " ".join(f"{value:9d}" for value in row))


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--taps",
        type=int,
        nargs="+",
        default=FIR_TAP_CANDIDATES,
        help="odd FIR tap counts to compare using validation accuracy",
    )
    args = parser.parse_args()
    if any(taps < 3 or taps % 2 == 0 for taps in args.taps):
        parser.error("tap counts must be odd integers greater than or equal to 3")
    if len(set(args.taps)) != len(args.taps):
        parser.error("tap counts must be unique")
    return args


if __name__ == "__main__":
    run_tuning(tuple(parse_args().taps))
