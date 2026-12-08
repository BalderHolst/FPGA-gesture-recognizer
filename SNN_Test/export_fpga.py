#!/usr/bin/env python3
"""
Export a trained IMU-SNN for Vitis HLS.
 
Writes one folder per filter (like train_CNN/hls_export):
    hls_export/raw/   hls_export/fir/   hls_export/iir/
each with
    snn_imu_weights.h   quantised weights, biases and constants (int16 / int32)
    snn_imu_preproc.h   normalisation, delta threshold, filter coefficients (for the PS code)
    snn_imu_testdata.h  test windows as spike words + labels + expected predictions
 
Vitis: one HLS component per filter (SNN_RAW, SNN_FIR, SNN_IIR). All use the code in hls_src/
and get their headers with the CFLAG  -I<path>/SNN_Test/hls_export/<filter>.
Optional: HLS_SRC_FILTER copies one model into hls_src/ as well (then hls_src/ must NOT be
combined with -I, because "snn_imu.h" would find the copy in hls_src/ first).
 
and prints the quantisation check:
    float model (same maths as snnTorch)  vs  integer model (same maths as the HLS code)
 
The integer model below is BIT-EXACT with hls_src/snn_imu.cpp, so the C testbench
must reproduce its predictions and scores exactly.
 
    python export_fpga.py                       # all three filters, threshold 0.3
    python export_fpga.py --filter iir          # only one filter
    python export_fpga.py --filter fir --threshold 0.5
"""
 
import argparse
from pathlib import Path
 
import numpy as np
 
import imu_pipeline as P
 
HERE = Path(__file__).resolve().parent
OUT_DIR = HERE / "snn_imu_out"
HLS_DIR = HERE / "hls_src"          # folder used by the Vitis HLS component
EXPORT_DIR = HERE / "hls_export"    # one subfolder per filter
FILTERS = ["raw", "fir", "iir"]
HLS_SRC_FILTER = None               # e.g. "iir": also copy this model to hls_src/.
                                    # None: hls_src/ only holds the code; Vitis gets the headers
                                    # with -I<...>/hls_export/<filter> (one HLS component per filter)
 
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
def export_one(filter_name, threshold, weights=None):
    """Quantise one trained model, check it and write its three headers. Returns a summary row."""
    wpath = weights or OUT_DIR / f"snn_{filter_name}_th{threshold}.pt"
    print(f"\n################ {filter_name.upper()} ################")
    print(f"weights : {wpath}")
    W1, b1, W2, b2 = load_weights(wpath)
    assert W1.shape == (HIDDEN, 12), f"expected fc1 {HIDDEN}x12, got {W1.shape} - HIDDEN must match training"
 
    # identical preprocessing and splits as in training (deterministic)
    data = P.prepare(filter_name, threshold=threshold)
    Xte, yte, _ = data["test"]
    Xva, yva, _ = data["val"]
 
    Q = quantise(W1, b1, W2, b2)
 
    print("=========== QUANTISATION CHECK ===========")
    row = {"filter": filter_name}
    for name, X, y in (("val", Xva, yva), ("test", Xte, yte)):
        ff = float_forward(X, W1, b1, W2, b2)
        pf = ff.argmax(1)
        si, m1, m2 = int_forward(X, Q)
        pi = si.argmax(1)
        print(f"{name:>4}: float acc {100 * (pf == y).mean():5.1f}%   int acc {100 * (pi == y).mean():5.1f}%   "
              f"float/int agreement {100 * (pf == pi).mean():5.1f}%")
        top2 = np.sort(ff, 1)[:, -2:]
        for i in np.where(pf != pi)[0]:
            print(f"      window {i}: float margin between best two classes = {top2[i, 1] - top2[i, 0]:.4f} (near-tie)")
        row[name] = (int((pi == y).sum()), len(y), 100 * (pf == pi).mean())
    print(f"scale   : weights x {Q['SCALE']} (largest power of two that fits int16)")
    print(f"weights int16 range W1 [{Q['W1'].min()}, {Q['W1'].max()}], W2 [{Q['W2'].min()}, {Q['W2'].max()}]")
    print(f"max |membrane| hidden {np.abs(m1).max()}, output {np.abs(m2).max()}  (int32 limit 2147483647)")
    print(f"max |score| {np.abs(si).max()}  (stored as 64-bit)")
 
    # write the headers into hls_export/<filter>/ (and into hls_src/ for the board model)
    score_te, _, _ = int_forward(Xte, Q)
    folders = [EXPORT_DIR / filter_name] + ([HLS_DIR] if filter_name == HLS_SRC_FILTER else [])
    for out in folders:
        out.mkdir(parents=True, exist_ok=True)
        write_weights_header(out / "snn_imu_weights.h", Q, data, filter_name, threshold)
        write_preproc_header(out / "snn_imu_preproc.h", data, filter_name, threshold)
        write_testdata_header(out / "snn_imu_testdata.h", pack_spikes(Xte), yte,
                              score_te.argmax(1), score_te)
        print(f"written : {out}  (weights, preproc, testdata with {len(Xte)} test windows)")
    return row
 
 
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--filter", default="all", choices=["all"] + FILTERS,
                    help="which model to export (default: all three)")
    ap.add_argument("--threshold", type=float, default=P.DELTA_THRESHOLD)
    ap.add_argument("--weights", default=None,
                    help="path to .pt or .npz (only with one --filter; default: snn_imu_out/snn_<filter>_th<threshold>.pt)")
    args = ap.parse_args()
 
    filters = FILTERS if args.filter == "all" else [args.filter]
    rows = [export_one(f, args.threshold, args.weights if len(filters) == 1 else None) for f in filters]
 
    print("\n================ SUMMARY (integer model = FPGA) ================")
    print(f"{'filter':>6} {'val acc':>16} {'test acc':>16} {'float/int agreement (test)':>28}")
    for r in rows:
        (va, nva, _), (te, nte, agr) = r["val"], r["test"]
        print(f"{r['filter']:>6} {va:>5}/{nva:<4}{100 * va / nva:5.1f}% {te:>5}/{nte:<4}{100 * te / nte:5.1f}% {agr:>26.1f}%")
    print(f"\nOne folder per filter in {EXPORT_DIR}")
    if HLS_SRC_FILTER is None:
        print("hls_src/ was not changed (HLS_SRC_FILTER = None, Vitis uses -I .../hls_export/<filter>).")
    elif HLS_SRC_FILTER in filters:
        print(f"hls_src/ now also contains the {HLS_SRC_FILTER.upper()} model.")
    print("The test accuracies should equal test_acc in snn_imu_out/results.json.")
 
 
if __name__ == "__main__":
    main()