#!/usr/bin/env python3
"""
IMU gesture pipeline (everything BEFORE the SNN) - numpy/scipy only.
 
    synthetic recordings  ->  causal FIR / IIR filter  ->  normalisation
                          ->  windows  ->  signed delta spike encoding
 
Use it now with SYNTHETIC sine-based gestures to prepare and test the SNN.
Later, replace `make_synthetic_dataset()` by a loader for your real
recordings (same output format: list of dicts with 'data' (N,6), 'label', ...).
 
Channels (6): ax, ay, az [g], gx, gy, gz [deg/s]
"""
 
from dataclasses import dataclass, field
from pathlib import Path
 
import numpy as np
from scipy import signal
 
# ============================================================
# CONFIGURATION
# ============================================================
FS = 104.0                     # sampling rate [Hz] (LSM6DSO32 output data rate)
WINDOW_S = 2.0                 # window length [s]
WINDOW = int(WINDOW_S * FS)    # 208 samples = 208 SNN time steps
 
# Real recordings: one folder per class inside DATA_DIR, e.g. data/circle/*.csv
# If DATA_DIR does not exist, synthetic gestures are used instead.
DATA_DIR = Path(__file__).resolve().parent.parent / "Data_augment" / "data"
# Already split (and augmented) data from augment_data.py: data_split/{train,val,test}/<class>/*.csv
# If this folder exists it is used first, and its split is taken as it is.
DATA_SPLIT_DIR = Path(__file__).resolve().parent.parent / "Data_augment" / "data_split"
CSV_COLUMNS = ["ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"]
CHANNELS = ["ax", "ay", "az", "gx", "gy", "gz"]
CLASSES = ["circle", "square", "triangle", "stroke", "idle"]   # order = label
 
# Filters (designed for FS = 100 Hz; gestures are mostly < 5 Hz)
FIR_TAPS = 31                  # linear phase -> constant delay of (31-1)/2 = 15 samples = 150 ms
FIR_CUTOFF_HZ = 8.0
IIR_ORDER = 2                  # Butterworth, low order -> small delay, non-linear phase
IIR_CUTOFF_HZ = 8.0
 
# Signed delta encoding threshold (in normalised units, i.e. multiples of the channel std)
DELTA_THRESHOLD = 0.3
 
 
# ============================================================
# 1) SYNTHETIC GESTURES (sine/cosine based)
# ============================================================
def _smooth_path(corners, n, rng):
    """Piecewise linear path through `corners`, each segment with a smooth
    (sine-shaped) velocity profile -> realistic start/stop at every corner."""
    segs = len(corners) - 1
    per = np.full(segs, n // segs)
    per[: n - per.sum()] += 1
    pts = []
    for i in range(segs):
        s = np.linspace(0, 1, per[i], endpoint=False)
        s = 0.5 - 0.5 * np.cos(np.pi * s)            # ease-in/ease-out (sine)
        pts.append(corners[i] + s[:, None] * (corners[i + 1] - corners[i]))
    return np.vstack(pts)
 
 
def _trajectory(cls, n, rng):
    """2-D hand path (metres) for one gesture, n samples long."""
    size = rng.uniform(0.15, 0.30)                    # gesture size 15-30 cm
    t = np.linspace(0, 1, n)
    if cls == "circle":
        direction = rng.choice([-1, 1])
        phase = 2 * np.pi * (0.5 - 0.5 * np.cos(np.pi * t))   # smooth start/stop
        p = size / 2 * np.stack([np.cos(phase) - 1, direction * np.sin(phase)], axis=1)
    elif cls == "square":
        c = np.array([[0, 0], [1, 0], [1, 1], [0, 1], [0, 0]], float) * size
        p = _smooth_path(c, n, rng)
    elif cls == "triangle":
        c = np.array([[0, 0], [1, 0], [0.5, 0.87], [0, 0]], float) * size
        p = _smooth_path(c, n, rng)
    elif cls == "stroke":
        ang = rng.uniform(0, 2 * np.pi)
        c = np.array([[0, 0], [np.cos(ang), np.sin(ang)]]) * size * 1.5
        p = _smooth_path(c, n, rng)
    else:  # idle
        p = np.zeros((n, 2))
    # random rotation of the drawing (sensor orientation / user style)
    a = rng.uniform(-0.4, 0.4)
    R = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]])
    return p @ R.T
 
 
def synth_recording(cls, rng, fs=FS, total_s=None):
    """One synthetic recording: rest - gesture - rest, 6 channels, with noise.
    Returns float32 array (N, 6) in physical units (g, deg/s)."""
    total_s = total_s or rng.uniform(2.6, 3.4)
    N = int(total_s * fs)
    dur = rng.uniform(0.9, 1.6)                       # drawing speed varies
    ng = int(dur * fs)
    start = rng.integers(int(0.3 * fs), N - ng - int(0.3 * fs))
 
    pos = np.zeros((N, 2))
    pos[start:start + ng] = _trajectory(cls, ng, rng)
    pos[start + ng:] = pos[start + ng - 1]
 
    dt = 1.0 / fs
    vel = np.gradient(pos, dt, axis=0)
    acc_ms2 = np.gradient(vel, dt, axis=0)
    acc = acc_ms2 / 9.81                              # m/s^2 -> g
 
    data = np.zeros((N, 6))
    tilt = rng.normal(0, 0.05, 3)                     # small static tilt -> gravity on all axes
    data[:, 0] = acc[:, 0] + tilt[0]
    data[:, 1] = acc[:, 1] + tilt[1]
    data[:, 2] = 1.0 + tilt[2] + 0.1 * acc[:, 0] * acc[:, 1]
    k = rng.uniform(80, 160)                          # wrist rotates while drawing
    data[:, 3] = k * vel[:, 1]
    data[:, 4] = -k * vel[:, 0]
    # gz: turning rate of the drawing direction (rad/s -> deg/s), damped when slow
    speed2 = (vel ** 2).sum(axis=1)
    turn = (vel[:, 0] * acc_ms2[:, 1] - vel[:, 1] * acc_ms2[:, 0]) / (speed2 + 0.01)
    data[:, 5] = 0.3 * np.degrees(turn) * speed2 / (speed2 + 0.001)
 
    # noise: white sensor noise + hand tremor (6-10 Hz) + vibration (25-40 Hz)
    tt = np.arange(N) / fs
    for c in range(6):
        scale = 0.02 if c < 3 else 2.0
        data[:, c] += rng.normal(0, scale, N)
        data[:, c] += scale * 1.5 * np.sin(2 * np.pi * rng.uniform(6, 10) * tt + rng.uniform(0, 6.3))
        data[:, c] += scale * 2.0 * np.sin(2 * np.pi * rng.uniform(25, 40) * tt + rng.uniform(0, 6.3))
    if cls == "idle":                                 # idle: some slow random drift
        data[:, :2] += np.cumsum(rng.normal(0, 0.002, (N, 2)), axis=0)
    return data.astype(np.float32), start, start + ng
 
 
def make_synthetic_dataset(n_per_class=60, n_users=3, seed=0):
    """List of recordings. Each: dict(data (N,6), label, cls, user, session, rec_id, g_start, g_end)."""
    rng = np.random.default_rng(seed)
    recs = []
    rid = 0
    for user in range(n_users):
        for label, cls in enumerate(CLASSES):
            for i in range(n_per_class // n_users):
                data, s, e = synth_recording(cls, rng)
                recs.append(dict(data=data, label=label, cls=cls, user=user,
                                 session=i % 2, rec_id=rid, g_start=s, g_end=e))
                rid += 1
    return recs
 
 
# ============================================================
# 2) SPLIT BY RECORDING (before windowing!)
# ============================================================
# ============================================================
# 1b) REAL RECORDINGS (CSV files, one folder per class)
# ============================================================
def _read_csv(path):
    """Read one recording -> (N, 6) float32 in raw sensor units (ACC_X ... GYRO_Z)."""
    with open(path) as f:
        header = f.readline().strip().split(",")
    cols = [header.index(c) for c in CSV_COLUMNS]
    raw = np.loadtxt(path, delimiter=",", skiprows=1, ndmin=2)
    return raw[:, cols].astype(np.float32)
 
 
def _drop_repeated_samples(x):
    """Remove rows that are an exact copy of the previous row.
    They come from reading the sensor again before it had a new sample."""
    keep = np.ones(len(x), bool)
    keep[1:] = np.any(x[1:] != x[:-1], axis=1)
    return x[keep], int((~keep).sum())
 
 
def _find_gesture(x, frac=0.25):
    """Rough gesture position from the gyroscope magnitude (no labels needed).
    Returns (start, end) sample indices of the part with clear motion."""
    g = np.linalg.norm(x[:, 3:] - np.median(x[:, 3:], axis=0), axis=1)
    k = max(int(0.1 * FS), 1)                                    # 0.1 s moving average
    g = np.convolve(g, np.ones(k) / k, mode="same")
    active = np.where(g > frac * g.max())[0]
    if len(active) == 0:
        return 0, len(x) - 1
    return int(active[0]), int(active[-1])
 
 
def load_recordings(data_dir=DATA_DIR, verbose=True):
    """All CSV files in data_dir/<class>/ -> list of recordings (same format as the synthetic ones)."""
    data_dir = Path(data_dir)
    recs, rid = [], 0
    for label, cls in enumerate(CLASSES):
        files = sorted((data_dir / cls).glob("*.csv"))
        n_dup, lengths = 0, []
        for f in files:
            x, d = _drop_repeated_samples(_read_csv(f))
            n_dup += d
            g0, g1 = _find_gesture(x)
            recs.append(dict(data=x, label=label, cls=cls, user=0, session=f.stem,
                             rec_id=rid, g_start=g0, g_end=g1, path=str(f)))
            lengths.append(len(x))
            rid += 1
        if verbose:
            if files:
                print(f"  {cls:<9} {len(files):3d} recordings, {min(lengths)}-{max(lengths)} samples "
                      f"({min(lengths) / FS:.1f}-{max(lengths) / FS:.1f} s), {n_dup} repeated samples removed")
            else:
                print(f"  {cls:<9}   0 recordings  (folder {data_dir / cls} missing or empty)")
    return recs
 
 
def split_recordings(recs, test_user=None, val_frac=0.15, test_frac=0.15, seed=1):
    """Split whole recordings into train/val/test, STRATIFIED: every class gets the
    same share in each split. With test_user set, that user goes entirely to test
    (claims about NEW users are then allowed); the rest is split per class into train/val."""
    rng = np.random.default_rng(seed)
    labels = sorted({r["label"] for r in recs})
    train, val, test = [], [], []
    if test_user is not None:
        test = [r for r in recs if r["user"] == test_user]
        recs = [r for r in recs if r["user"] != test_user]
        test_frac = 0.0
    for lab in labels:                                  # split each class separately
        cls = [r for r in recs if r["label"] == lab]
        idx = rng.permutation(len(cls))
        nt, nv = int(round(len(cls) * test_frac)), int(round(len(cls) * val_frac))
        test += [cls[i] for i in idx[:nt]]
        val += [cls[i] for i in idx[nt:nt + nv]]
        train += [cls[i] for i in idx[nt + nv:]]
    return train, val, test
 
 
# ============================================================
# 3) CAUSAL FILTERS (per recording, state starts at the first sample)
# ============================================================
@dataclass
class FilterBank:
    name: str                       # "raw", "fir", "iir"
    b: np.ndarray = field(default=None)
    a: np.ndarray = field(default=None)
 
    @property
    def delay_samples(self):
        if self.name == "fir":
            return (len(self.b) - 1) / 2
        if self.name == "iir":      # group delay at 1 Hz (typical gesture frequency)
            w, gd = signal.group_delay((self.b, self.a), w=[1.0], fs=FS)
            return float(gd[0])
        return 0.0
 
 
def make_filter(name):
    if name == "fir":
        b = signal.firwin(FIR_TAPS, FIR_CUTOFF_HZ, fs=FS)
        return FilterBank("fir", b, np.array([1.0]))
    if name == "iir":
        b, a = signal.butter(IIR_ORDER, IIR_CUTOFF_HZ, fs=FS)
        assert np.all(np.abs(np.roots(a)) < 1), "IIR unstable"
        return FilterBank("iir", b, a)
    return FilterBank("raw")
 
 
def apply_filter(fb, data):
    """Causal filtering of one recording (N,6). State is initialised with the
    first sample (steady state) -> no start-up jump; NOT carried across recordings."""
    if fb.name == "raw":
        return data.copy()
    out = np.empty_like(data)
    zi0 = signal.lfilter_zi(fb.b, fb.a)
    for c in range(data.shape[1]):
        out[:, c], _ = signal.lfilter(fb.b, fb.a, data[:, c], zi=zi0 * data[0, c])
    return out
 
 
# ============================================================
# 4) NORMALISATION (fit on TRAINING data only)
# ============================================================
def fit_normaliser(train_recs_filtered):
    allx = np.concatenate(train_recs_filtered, axis=0)
    return allx.mean(axis=0), allx.std(axis=0) + 1e-6
 
 
def normalise(x, mean, std):
    return (x - mean) / std
 
 
# ============================================================
# 5) WINDOWS (one per recording, centred on the gesture; idle: random)
# ============================================================
def make_window(x, rec, rng, jitter_s=0.2):
    """Cut a WINDOW-sample window around the gesture (with random jitter).
    For real data with automatic segmentation, replace this by sliding windows."""
    # recordings shorter than one window are extended by repeating the first/last value
    pad = max(0, WINDOW - len(x))
    offset = pad // 2
    if pad:
        x = np.pad(x, ((offset, pad - offset), (0, 0)), mode="edge")
    N = len(x)
    if rec["cls"] != "idle":
        centre = offset + (rec["g_start"] + rec["g_end"]) // 2
    else:
        centre = int(rng.integers(WINDOW // 2, N - WINDOW // 2 + 1))
    centre += int(rng.uniform(-jitter_s, jitter_s) * FS)
    s = int(np.clip(centre - WINDOW // 2, 0, N - WINDOW))
    return x[s:s + WINDOW]
 
 
# ============================================================
# 6) SIGNED DELTA SPIKE ENCODING
# ============================================================
def delta_encode(win, threshold=DELTA_THRESHOLD):
    """Signed delta (send-on-delta) encoding, causal, one SNN time step per sample.
 
    For each channel a reference value follows the signal:
        x - ref >= +threshold  -> ON  spike, ref += threshold
        x - ref <= -threshold  -> OFF spike, ref -= threshold
    At most one spike per channel and time step (binary input).
    Output: (T, 2*C) uint8, columns = [ch0_ON, ch0_OFF, ch1_ON, ch1_OFF, ...]
    Positive changes -> ON neurons, negative changes -> OFF neurons."""
    T, C = win.shape
    spikes = np.zeros((T, 2 * C), np.uint8)
    ref = win[0].copy()
    for t in range(T):
        d = win[t] - ref
        on = d >= threshold
        off = d <= -threshold
        spikes[t, 0::2] = on
        spikes[t, 1::2] = off
        ref = ref + threshold * on - threshold * off
    return spikes
 
 
def build_split(recs, fb, mean, std, rng, threshold=DELTA_THRESHOLD):
    """recordings -> (spikes (N,T,12), labels (N,), normalised windows (N,T,6))"""
    X, Y, W = [], [], []
    for r in recs:
        x = normalise(apply_filter(fb, r["data"]), mean, std)
        w = make_window(x, r, rng)
        X.append(delta_encode(w, threshold))
        Y.append(r["label"])
        W.append(w)
    return np.asarray(X), np.asarray(Y), np.asarray(W, np.float32)
 
 
_SOURCE_PRINTED = False
 
 
def get_recordings(n_per_class=60, seed=0):
    """Priority: 1) DATA_SPLIT_DIR (already split by augment_data.py) -> dict train/val/test
                 2) DATA_DIR (one folder per class) -> list, split here
                 3) synthetic gestures -> list, split here"""
    global _SOURCE_PRINTED
    if (DATA_SPLIT_DIR / "train").is_dir():
        out = {}
        for name in ("train", "val", "test"):
            if not _SOURCE_PRINTED:
                print(f"[{name}]")
            out[name] = load_recordings(DATA_SPLIT_DIR / name, verbose=not _SOURCE_PRINTED)
        if not _SOURCE_PRINTED:
            print(f"Using SPLIT recordings from {DATA_SPLIT_DIR} "
                  f"(train {len(out['train'])}, val {len(out['val'])}, test {len(out['test'])})")
        _SOURCE_PRINTED = True
        if len({r["cls"] for r in out["train"]}) < 2:
            raise RuntimeError("Need recordings of at least 2 classes to train - add more class folders.")
        return out
    if DATA_DIR.is_dir():
        recs = load_recordings(DATA_DIR, verbose=not _SOURCE_PRINTED)
        classes = sorted({r["cls"] for r in recs})
        if not _SOURCE_PRINTED:
            print(f"Using REAL recordings from {DATA_DIR} ({len(recs)} files, classes: {', '.join(classes)})")
        _SOURCE_PRINTED = True
        if len(classes) < 2:
            raise RuntimeError("Need recordings of at least 2 classes to train - add more class folders.")
        return recs
    if not _SOURCE_PRINTED:
        print(f"No folder {DATA_DIR} - using SYNTHETIC gestures")
        _SOURCE_PRINTED = True
    return make_synthetic_dataset(n_per_class=n_per_class, seed=seed)
 
 
def prepare(filter_name="raw", threshold=DELTA_THRESHOLD, n_per_class=60, seed=0, test_user=None):
    """Full pipeline for one filter condition. Returns dict with train/val/test arrays."""
    recs = get_recordings(n_per_class=n_per_class, seed=seed)
    if isinstance(recs, dict):                       # already split by augment_data.py
        tr, va, te = recs["train"], recs["val"], recs["test"]
    else:
        tr, va, te = split_recordings(recs, test_user=test_user)
    fb = make_filter(filter_name)
    mean, std = fit_normaliser([apply_filter(fb, r["data"]) for r in tr])
    rng = np.random.default_rng(seed + 7)
    out = {"filter": fb, "mean": mean, "std": std}
    for name, part in (("train", tr), ("val", va), ("test", te)):
        out[name] = build_split(part, fb, mean, std, rng, threshold)
    return out
 
 
if __name__ == "__main__":
    # quick self-test of the pipeline (no neural network involved)
    for f in ("raw", "fir", "iir"):
        d = prepare(f)
        Xtr, ytr, _ = d["train"]
        rate = Xtr.mean()
        print(f"{f:>4}: train {Xtr.shape}, val {d['val'][0].shape}, test {d['test'][0].shape}, "
              f"input spikes/window {Xtr.sum(axis=(1, 2)).mean():6.1f}  "
              f"(activity {100 * rate:4.1f} %), filter delay {d['filter'].delay_samples:4.1f} samples")