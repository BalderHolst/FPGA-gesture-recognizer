#!/usr/bin/env python3
"""
Split IMU recordings into train / val / test and create augmented copies of the
TRAINING recordings only. Works on the raw CSV files and writes CSV files in the
same format, so the output can be used by any model (CNN or SNN).
 
Input  (one folder per class):          Output:
    IMU_recorder/recordings/                Data_augment/data_split/
      circle/*.csv                            train/circle/  originals + augmented copies
      square/*.csv                            val/circle/    originals only
      ...                                     test/circle/   originals only
                                              ...           (same for every class)
                                              split.csv      which file went where
 
Why split first: an augmented copy of a test recording must never end up in the
training set, otherwise the test result is too optimistic.
 
Usage:
    python augment_data.py                     # TRAIN_SAMPLES_PER_CLASS training samples per class
    python augment_data.py --per-class 800     # 800 training samples per class
    python augment_data.py --per-class 0       # only split, no augmentation
 
CSV format (in and out): timestamp_seconds,ACC_X,ACC_Y,ACC_Z,GYRO_X,GYRO_Y,GYRO_Z
"""
 
import argparse
import csv
import shutil
from pathlib import Path
 
import numpy as np
 
# ============================================================
# SETTINGS
# ============================================================
# Folders (relative to this script, so it works on every computer with the same repository)
#   FPGA-gesture-recognizer/
#     IMU_recorder/recordings/<class>/*.csv   <- real recordings (input)
#     Data_augment/augment_data.py            <- this script
#     Data_augment/data_split/                <- output
HERE = Path(__file__).resolve().parent
INPUT_DIR = HERE.parent / "IMU_recorder" / "recordings"
OUTPUT_DIR = HERE / "data_split"
 
# Expected class folders (a folder with another name is still processed, but a warning is shown)
KNOWN_CLASSES = ["circle", "square", "triangle", "stroke", "idle"]
 
FS = 104.0                                  # sampling rate of the sensor [Hz]
COLUMNS = ["ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"]
 
# Number of TRAINING samples per class (originals + augmented copies).
# Example: 38 original circles and TRAIN_SAMPLES_PER_CLASS = 400 -> 362 copies are made.
# Set to None to use a fixed number of copies per recording instead (--copies).
TRAIN_SAMPLES_PER_CLASS = 400
 
VAL_FRAC = 0.15                             # share of recordings per class for validation
TEST_FRAC = 0.15                            # share of recordings per class for test
 
# Augmentation ranges (each copy draws random values inside these ranges)
SPEED_RANGE = (0.8, 1.2)                    # 0.8 = drawn 20 % slower, 1.2 = 20 % faster
SCALE_RANGE = (0.8, 1.2)                    # size of the movement (gravity is not scaled)
ROTATION_DEG = 15.0                         # rotation of the sensor around its z-axis [deg]
NOISE_ACC = 30.0                            # extra noise on the accelerometer [raw units]
NOISE_GYRO = 60.0                           # extra noise on the gyroscope [raw units]
 
INT16_MIN, INT16_MAX = -32768, 32767
 
 
# ============================================================
# READ / WRITE
# ============================================================
def read_recording(path):
    """CSV -> (N, 6) float array in raw sensor units."""
    with open(path) as f:
        header = f.readline().strip().split(",")
    cols = [header.index(c) for c in COLUMNS]
    raw = np.loadtxt(path, delimiter=",", skiprows=1, ndmin=2)
    return raw[:, cols].astype(np.float64)
 
 
def write_recording(path, x):
    """(N, 6) array -> CSV with a clean timestamp at FS (sample index / FS)."""
    x = np.clip(np.round(x), INT16_MIN, INT16_MAX)
    t = np.arange(len(x)) / FS
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["timestamp_seconds"] + COLUMNS)
        for ti, row in zip(t, x):
            w.writerow([f"{ti:.6f}"] + [f"{v:.1f}" for v in row])
 
 
def drop_repeated_samples(x):
    """Remove rows that are an exact copy of the previous row (sensor read twice)."""
    keep = np.ones(len(x), bool)
    keep[1:] = np.any(x[1:] != x[:-1], axis=1)
    return x[keep]
 
 
# ============================================================
# AUGMENTATIONS (each one imitates something that also happens in reality)
# ============================================================
def change_speed(x, factor):
    """Draw the gesture faster (factor > 1) or slower (factor < 1): resample in time."""
    n_new = max(int(round(len(x) / factor)), 2)
    t_old = np.arange(len(x))
    t_new = np.linspace(0, len(x) - 1, n_new)
    return np.column_stack([np.interp(t_new, t_old, x[:, c]) for c in range(x.shape[1])])
 
 
def change_size(x, factor):
    """Bigger / smaller movement. Gravity (the resting part of the accelerometer) stays the same."""
    y = x.copy()
    gravity = np.median(x[:, :3], axis=0)
    y[:, :3] = gravity + factor * (x[:, :3] - gravity)
    y[:, 3:] = factor * x[:, 3:]
    return y
 
 
def rotate_sensor(x, deg):
    """Sensor mounted slightly rotated around its own z-axis: rotate x/y of acc AND gyro together."""
    a = np.deg2rad(deg)
    c, s = np.cos(a), np.sin(a)
    y = x.copy()
    for i, j in ((0, 1), (3, 4)):                       # (ACC_X, ACC_Y) and (GYRO_X, GYRO_Y)
        y[:, i] = c * x[:, i] - s * x[:, j]
        y[:, j] = s * x[:, i] + c * x[:, j]
    return y
 
 
def add_noise(x, rng):
    y = x.copy()
    y[:, :3] += rng.normal(0, NOISE_ACC, (len(x), 3))
    y[:, 3:] += rng.normal(0, NOISE_GYRO, (len(x), 3))
    return y
 
 
def augment(x, rng):
    """One random augmented copy of a recording. Returns the copy and the values used."""
    p = dict(speed=rng.uniform(*SPEED_RANGE),
             size=rng.uniform(*SCALE_RANGE),
             rot=rng.uniform(-ROTATION_DEG, ROTATION_DEG))
    y = change_speed(x, p["speed"])
    y = change_size(y, p["size"])
    y = rotate_sensor(y, p["rot"])
    y = add_noise(y, rng)
    return y, p
 
 
# ============================================================
# SPLIT (whole recordings, stratified per class)
# ============================================================
def split_files(files, rng):
    idx = rng.permutation(len(files))
    n_test = int(round(len(files) * TEST_FRAC))
    n_val = int(round(len(files) * VAL_FRAC))
    if len(files) >= 3:                                 # at least one recording per split if possible
        n_test, n_val = max(n_test, 1), max(n_val, 1)
    test = [files[i] for i in idx[:n_test]]
    val = [files[i] for i in idx[n_test:n_test + n_val]]
    train = [files[i] for i in idx[n_test + n_val:]]
    return train, val, test
 
 
# ============================================================
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--input", default=str(INPUT_DIR), help="folder with one sub-folder per class")
    ap.add_argument("--output", default=str(OUTPUT_DIR), help="output folder (will be overwritten)")
    ap.add_argument("--per-class", type=int, default=TRAIN_SAMPLES_PER_CLASS,
                    help="training samples per class incl. originals (default: TRAIN_SAMPLES_PER_CLASS)")
    ap.add_argument("--copies", type=int, default=10,
                    help="copies per training recording, only used if --per-class is not set")
    ap.add_argument("--seed", type=int, default=1, help="random seed (same seed = same split)")
    args = ap.parse_args()
 
    src, dst = Path(args.input), Path(args.output)
    if not src.is_dir():
        raise SystemExit(f"Input folder not found: {src}")
    classes = sorted(d.name for d in src.iterdir() if d.is_dir())
    if not classes:
        raise SystemExit(f"No class folders found in {src}")
    print(f"Input : {src}\nOutput: {dst}\n")
    unknown = [c for c in classes if c not in KNOWN_CLASSES]
    missing = [c for c in KNOWN_CLASSES if c not in classes]
    if unknown:
        print(f"WARNING: unexpected folder name(s) {unknown} - check the spelling, expected {KNOWN_CLASSES}")
    if missing:
        print(f"WARNING: no folder for {missing}")
    if dst.exists():
        shutil.rmtree(dst)
    rng = np.random.default_rng(args.seed)
 
    log = [["split", "class", "file", "source", "speed", "size", "rotation_deg"]]
    print(f"{'class':<10}{'files':>7}{'train':>7}{'val':>6}{'test':>6}{'train+aug':>11}")
    for cls in classes:
        files = sorted((src / cls).glob("*.csv"))
        train, val, test = split_files(files, rng)
 
        # validation and test: original files, unchanged
        for name, part in (("val", val), ("test", test)):
            for f in part:
                (dst / name / cls).mkdir(parents=True, exist_ok=True)
                shutil.copy(f, dst / name / cls / f.name)
                log.append([name, cls, f.name, f.name, "", "", ""])
 
        # how many copies per training recording
        if args.per_class is not None:
            n_aug = max(0, args.per_class - len(train))         # copies needed to reach the target
            copies = [n_aug // len(train) + (1 if i < n_aug % len(train) else 0) for i in range(len(train))] \
                if train else []
        else:
            copies = [args.copies] * len(train)
 
        # training: original + augmented copies
        n_train = 0
        for f, n_copies in zip(train, copies):
            (dst / "train" / cls).mkdir(parents=True, exist_ok=True)
            shutil.copy(f, dst / "train" / cls / f.name)
            log.append(["train", cls, f.name, f.name, "", "", ""])
            n_train += 1
            x = drop_repeated_samples(read_recording(f))
            for k in range(n_copies):
                y, p = augment(x, rng)
                name = f"{f.stem}_aug{k + 1:02d}.csv"
                write_recording(dst / "train" / cls / name, y)
                log.append(["train", cls, name, f.name, f"{p['speed']:.3f}", f"{p['size']:.3f}", f"{p['rot']:.1f}"])
                n_train += 1
        print(f"{cls:<10}{len(files):>7}{len(train):>7}{len(val):>6}{len(test):>6}{n_train:>11}")
 
    with open(dst / "split.csv", "w", newline="") as f:
        csv.writer(f).writerows(log)
    print(f"\nWritten to {dst}  (train, val, test, split.csv)")
 
 
if __name__ == "__main__":
    main()