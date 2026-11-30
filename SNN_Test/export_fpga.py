#!/usr/bin/env python3
"""
Export a trained IMU-SNN for Vitis HLS.

Writes into hls_src/:
    snn_imu_weights.h   quantised weights, biases and constants (int16 / int32)
    snn_imu_testdata.h  test windows as spike words + labels + expected predictions

and prints the quantisation check:
    float model (same maths as snnTorch)  vs  integer model (same maths as the HLS code)

The integer model below is BIT-EXACT with hls_src/snn_imu.cpp, so the C testbench
must reproduce its predictions and scores exactly.

    python export_fpga.py                       # FIR, threshold 0.3 (default run of snn_imu_train.py)
    python export_fpga.py --filter iir
    python export_fpga.py --filter fir --threshold 0.5
"""

import argparse
from pathlib import Path

import numpy as np

import imu_pipeline as P

HERE = Path(__file__).resolve().parent
OUT_DIR = HERE / "snn_imu_out"
HLS_DIR = HERE / "hls_src"

# ---- must match snn_imu_train.py -----------------------------------------
HIDDEN = 64
BETA_HIDDEN = 0.95
BETA_OUT = 0.98
THRESHOLD = 1.0

# ---- fixed-point format ---------------------------------------------------
MAX_SCALE = 2 ** 14     # weights, biases and membranes are stored as value * SCALE (int16 / int32);
                        # SCALE = largest power of two <= MAX_SCALE for which all weights fit int16
BETA_SHIFT = 15         # beta stored as round(beta * 2^15); leak = (mem * BETA_Q + 2^14) >> 15 (rounded)


# ============================================================
# Load trained weights (from snn_imu_train.py)
# ============================================================
def load_weights(path):
    """Returns float numpy arrays W1 (H,12), b1 (H,), W2 (5,H), b2 (5,)."""
    path = Path(path)
    if path.suffix == ".npz":                      # plain numpy file (used for testing)
        d = np.load(path)
        return d["W1"], d["b1"], d["W2"], d["b2"]
    import torch                                    # .pt saved by snn_imu_train.py
    sd = torch.load(path, map_location="cpu")
    g = lambda k: sd[k].detach().cpu().numpy().astype(np.float64)
    return g("fc1.weight"), g("fc1.bias"), g("fc2.weight"), g("fc2.bias")


# ============================================================
# Float reference (same maths as snnTorch Leaky, forward pass)
# ============================================================
def float_forward(X, W1, b1, W2, b2):
    """X: (N, T, 12) spikes -> scores (N, 5). Spike if mem > threshold (strict, as snnTorch)."""
    N, T, _ = X.shape
    mem1 = np.zeros((N, W1.shape[0]))
    spk1 = np.zeros((N, W1.shape[0]))
    mem2 = np.zeros((N, W2.shape[0]))
    score = np.zeros((N, W2.shape[0]))
    for t in range(T):
        mem1 = BETA_HIDDEN * mem1 + X[:, t] @ W1.T + b1 - spk1 * THRESHOLD   # reset from previous spike
        spk1 = (mem1 > THRESHOLD).astype(np.float64)
        mem2 = BETA_OUT * mem2 + spk1 @ W2.T + b2
        score += mem2
    return score / T


# ============================================================
# Integer model = exactly what the HLS code computes
# ============================================================
def choose_scale(W1, W2):
    wmax = max(np.abs(W1).max(), np.abs(W2).max(), 1e-9)
    scale = MAX_SCALE
    while scale > 1 and wmax * scale >= 32767:
        scale //= 2
    return scale


def quantise(W1, b1, W2, b2):
    scale = choose_scale(W1, W2)
    q = lambda a: np.round(a * scale).astype(np.int64)
    Q = dict(W1=q(W1), b1=q(b1), W2=q(W2), b2=q(b2), SCALE=scale,
             VTH=int(round(THRESHOLD * scale)),
             BETA1=int(round(BETA_HIDDEN * 2 ** BETA_SHIFT)),
             BETA2=int(round(BETA_OUT * 2 ** BETA_SHIFT)))
    for k in ("W1", "W2"):
        assert np.abs(Q[k]).max() < 2 ** 15, f"{k} does not fit int16"
    return Q


def int_forward(X, Q):
    """Bit-exact model of snn_imu.cpp. Python >> on negative ints = floor = arithmetic shift in C.
    The leak is rounded to nearest (+ 2^(BETA_SHIFT-1) before the shift) to avoid a negative drift."""
    rnd = 1 << (BETA_SHIFT - 1)
    N, T, _ = X.shape
    H, C = Q["W1"].shape[0], Q["W2"].shape[0]
    mem1 = np.zeros((N, H), np.int64)
    spk1 = np.zeros((N, H), np.int64)
    mem2 = np.zeros((N, C), np.int64)
    score = np.zeros((N, C), np.int64)
    for t in range(T):
        mem1 = ((mem1 * Q["BETA1"] + rnd) >> BETA_SHIFT) + X[:, t].astype(np.int64) @ Q["W1"].T + Q["b1"] - spk1 * Q["VTH"]
        spk1 = (mem1 > Q["VTH"]).astype(np.int64)
        mem2 = ((mem2 * Q["BETA2"] + rnd) >> BETA_SHIFT) + spk1 @ Q["W2"].T + Q["b2"]
        score += mem2
    return score, mem1, mem2


# ============================================================
# C header writers
# ============================================================
def c_array(name, a, ctype):
    a = np.asarray(a)
    if a.ndim == 1:
        body = ", ".join(str(int(v)) for v in a)
        return f"static const {ctype} {name}[{a.shape[0]}] = {{{body}}};\n"
    rows = ",\n    ".join("{" + ", ".join(str(int(v)) for v in r) + "}" for r in a)
    return f"static const {ctype} {name}[{a.shape[0]}][{a.shape[1]}] = {{\n    {rows}\n}};\n"


def cf(v):
    """float literal that is valid C, e.g. 1 -> 1.0000000e+00f"""
    return f"{float(v):.9e}f"


def pack_spikes(X):
    """(N, T, 12) bits -> (N, T) uint16 words; bit k = input neuron k ([ch0_ON, ch0_OFF, ch1_ON, ...])."""
    w = (1 << np.arange(X.shape[2])).astype(np.int64)
    return (X.astype(np.int64) * w).sum(axis=2)


def write_weights_header(path, Q, data, filter_name, threshold):
    s = []
    s.append("// Auto-generated by export_fpga.py - do not edit by hand\n")
    s.append(f"// filter = {filter_name}, delta threshold = {threshold}, fs = {P.FS} Hz\n")
    s.append("#ifndef SNN_IMU_WEIGHTS_H\n#define SNN_IMU_WEIGHTS_H\n\n#include <stdint.h>\n\n")
    s.append(f"#define SNN_T          {P.WINDOW}   // time steps per window (= samples)\n")
    s.append(f"#define SNN_IN         {Q['W1'].shape[1]}   // input neurons (6 channels x ON/OFF)\n")
    s.append(f"#define SNN_HIDDEN     {Q['W1'].shape[0]}\n")
    s.append(f"#define SNN_OUT        {Q['W2'].shape[0]}\n")
    s.append(f"#define SNN_VTH        {Q['VTH']}   // threshold 1.0 * SNN_W_SCALE\n")
    s.append(f"#define SNN_BETA1_Q    {Q['BETA1']}   // {BETA_HIDDEN} * 2^{BETA_SHIFT}\n")
    s.append(f"#define SNN_BETA2_Q    {Q['BETA2']}   // {BETA_OUT} * 2^{BETA_SHIFT}\n")
    s.append(f"#define SNN_BETA_SHIFT {BETA_SHIFT}\n")
    s.append(f"#define SNN_W_SCALE    {Q['SCALE']}\n\n")
    s.append("// class order: " + ", ".join(f"{i} = {c}" for i, c in enumerate(P.CLASSES)) + "\n\n")
    s.append("// weights [to][from], scaled by SNN_W_SCALE\n")
    s.append(c_array("W1", Q["W1"], "int16_t"))
    s.append(c_array("B1", Q["b1"], "int32_t"))
    s.append(c_array("W2", Q["W2"], "int16_t"))
    s.append(c_array("B2", Q["b2"], "int32_t"))
    s.append("\n#endif\n")
    path.write_text("".join(s))


def write_preproc_header(path, data, filter_name, threshold):
    """Constants the PS (or PL) needs for filtering, normalisation and spike encoding.
    Must be the same values as used in training."""
    mean, std = data["mean"], data["std"]
    fb = data["filter"]
    s = []
    s.append("// Auto-generated by export_fpga.py - preprocessing constants (float, from the TRAINING data)\n")
    s.append(f"// filter = {filter_name}, fs = {P.FS} Hz, channel order = ax, ay, az, gx, gy, gz\n")
    s.append("#ifndef SNN_IMU_PREPROC_H\n#define SNN_IMU_PREPROC_H\n\n")
    s.append("static const float NORM_MEAN[6] = {" + ", ".join(cf(v) for v in mean) + "};\n")
    s.append("static const float NORM_STD[6]  = {" + ", ".join(cf(v) for v in std) + "};\n")
    s.append(f"static const float DELTA_THRESHOLD = {cf(threshold)};\n")
    if fb.name != "raw":
        s.append(f"// {fb.name.upper()} filter coefficients (float): y = sum(b*x) - sum(a[1:]*y)\n")
        s.append(f"static const float FILT_B[{len(fb.b)}] = {{" + ", ".join(cf(v) for v in fb.b) + "};\n")
        s.append(f"static const float FILT_A[{len(fb.a)}] = {{" + ", ".join(cf(v) for v in fb.a) + "};\n")
    s.append("\n#endif\n")
    path.write_text("".join(s))


def write_testdata_header(path, words, labels, pred_int, score_int):
    s = []
    s.append("// Auto-generated by export_fpga.py - test windows for the C simulation\n")
    s.append("#ifndef SNN_IMU_TESTDATA_H\n#define SNN_IMU_TESTDATA_H\n\n#include <stdint.h>\n\n")
    s.append(f"#define N_TEST {len(words)}\n\n")
    s.append("static const char *SNN_CLASSES[] = {" + ", ".join(f'"{c}"' for c in P.CLASSES) + "};\n\n")
    s.append("// spike words per time step: bit k = input neuron k\n")
    s.append(c_array("TEST_SPIKES", words, "uint16_t"))
    s.append(c_array("TEST_LABELS", labels, "int"))
    s.append("// expected results of the Python integer model (must match the HLS code exactly)\n")
    s.append(c_array("EXPECTED_PRED", pred_int, "int"))
    s.append(c_array("EXPECTED_SCORE", score_int, "long long"))
    s.append("\n#endif\n")
    path.write_text("".join(s))


# ============================================================
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--filter", default="fir", choices=["raw", "fir", "iir"])
    ap.add_argument("--threshold", type=float, default=P.DELTA_THRESHOLD)
    ap.add_argument("--weights", default=None, help="path to .pt or .npz (default: snn_imu_out/snn_<filter>_th<threshold>.pt)")
    args = ap.parse_args()

    wpath = args.weights or OUT_DIR / f"snn_{args.filter}_th{args.threshold}.pt"
    print(f"weights : {wpath}")
    W1, b1, W2, b2 = load_weights(wpath)
    assert W1.shape == (HIDDEN, 12), f"expected fc1 {HIDDEN}x12, got {W1.shape} - HIDDEN must match training"

    # identical preprocessing and splits as in training (deterministic)
    data = P.prepare(args.filter, threshold=args.threshold)
    Xte, yte, _ = data["test"]
    Xva, yva, _ = data["val"]

    Q = quantise(W1, b1, W2, b2)

    print("\n=========== QUANTISATION CHECK ===========")
    for name, X, y in (("val", Xva, yva), ("test", Xte, yte)):
        pf = float_forward(X, W1, b1, W2, b2).argmax(1)
        si, m1, m2 = int_forward(X, Q)
        pi = si.argmax(1)
        print(f"{name:>4}: float acc {100 * (pf == y).mean():5.1f}%   int acc {100 * (pi == y).mean():5.1f}%   "
              f"float/int agreement {100 * (pf == pi).mean():5.1f}%")
        ff = float_forward(X, W1, b1, W2, b2)
        top2 = np.sort(ff, 1)[:, -2:]
        near = np.where(pf != pi)[0]
        for i in near:
            print(f"      window {i}: float margin between best two classes = {top2[i, 1] - top2[i, 0]:.4f} (near-tie)")
    print(f"scale   : weights x {Q['SCALE']} (largest power of two that fits int16)")
    print(f"weights int16 range W1 [{Q['W1'].min()}, {Q['W1'].max()}], W2 [{Q['W2'].min()}, {Q['W2'].max()}]")
    print(f"max |membrane| hidden {np.abs(m1).max()}, output {np.abs(m2).max()}  (int32 limit 2147483647)")
    print(f"max |score| {np.abs(si).max()}  (stored as 64-bit)")
    print("The 'float acc' on test should equal test_acc in snn_imu_out/results.json.")

    HLS_DIR.mkdir(exist_ok=True)
    score_te, _, _ = int_forward(Xte, Q)
    write_weights_header(HLS_DIR / "snn_imu_weights.h", Q, data, args.filter, args.threshold)
    write_preproc_header(HLS_DIR / "snn_imu_preproc.h", data, args.filter, args.threshold)
    write_testdata_header(HLS_DIR / "snn_imu_testdata.h", pack_spikes(Xte), yte,
                          score_te.argmax(1), score_te)
    print(f"\nwritten : {HLS_DIR / 'snn_imu_weights.h'}")
    print(f"written : {HLS_DIR / 'snn_imu_preproc.h'}  (for the PS code later)")
    print(f"written : {HLS_DIR / 'snn_imu_testdata.h'}  ({len(Xte)} test windows)")


if __name__ == "__main__":
    main()
