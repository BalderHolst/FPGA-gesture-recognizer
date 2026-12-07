#!/usr/bin/env python3
"""
Replay test: send IMU test windows from the PC to the FPGA over UART (like the Lecture 8 lab).
 
    PC (this script)                          Zynq board (helloworld.c)
    read recordings, filter, normalise,
    delta-encode -> 208 spike words   --->    write words into the AXI BRAM
                                              start the SNN IP, wait, measure time
    compare, accuracy, confusion      <---    prediction, time (us), 5 scores
 
Packets (little-endian, 115200 baud):
    PC -> board : 0xAA 0x55 + 208 x uint16 spike words                 = 418 bytes
    board -> PC : 0xA5 + pred (uint8) + time_us (uint32) + 5 x int64 scores + 0x5A = 47 bytes
 
The FPGA contains ONE trained model (the one exported last). --filter and --threshold
must be the same as in that export, otherwise the spikes do not fit the weights.
 
    python uart_test.py --port COM5                     # IIR, threshold 0.3, test split
    python uart_test.py --port COM5 --split val
    python uart_test.py --port COM5 --repeat 5          # every window 5 times (timing statistics)
 
Close the serial monitor in Vitis first: only one program can use the COM port.
Find the port: Windows Device Manager -> Ports (COM & LPT) -> "USB Serial Port (COMx)".
"""
 
import argparse
import struct
import time
 
import numpy as np
 
import imu_pipeline as P
import export_fpga as E
 
# ---- packet format (must match helloworld.c) -----------------------------
TX_HEADER = bytes([0xAA, 0x55])
RX_START = 0xA5
RX_END = 0x5A
RX_BODY = struct.Struct("<BI5qB")      # pred, time_us, 5 scores, end byte  (46 bytes after 0xA5)
 
 
# ============================================================
# 1) Talk to the board
# ============================================================
def send_window(ser, words):
    """Send one window: header + spike words as uint16 little-endian."""
    ser.write(TX_HEADER + np.asarray(words, dtype="<u2").tobytes())
 
 
def receive_result(ser, timeout_s=3.0):
    """Wait for 0xA5, then read the rest of the answer. Text printed by the board is skipped."""
    t_end = time.perf_counter() + timeout_s
    while time.perf_counter() < t_end:
        b = ser.read(1)
        if b and b[0] == RX_START:
            body = ser.read(RX_BODY.size)
            if len(body) != RX_BODY.size:
                break
            pred, time_us, *rest = RX_BODY.unpack(body)
            scores, end = rest[:5], rest[5]
            if end != RX_END:
                raise RuntimeError("Answer from the board has a wrong end byte - packet out of sync.")
            return pred, time_us, np.array(scores, dtype=np.int64)
    raise TimeoutError("No answer from the board. Is the program running on the board, "
                       "is the COM port right, and is the Vitis serial monitor closed?")
 
 
# ============================================================
# 2) Live plot: confusion matrix that grows with every window
# ============================================================
def setup_plot(classes):
    import matplotlib.pyplot as plt
    plt.ion()                                                  # interactive: window updates while running
    fig, ax = plt.subplots(figsize=(6, 5))
    n = len(classes)
    im = ax.imshow(np.zeros((n, n)), cmap="Blues", vmin=0, vmax=1)
    ax.set_xticks(range(n), classes, rotation=30)
    ax.set_yticks(range(n), classes)
    ax.set_xlabel("predicted by FPGA")
    ax.set_ylabel("true gesture")
    texts = [[ax.text(c, r, "0", ha="center", va="center") for c in range(n)] for r in range(n)]
    ax.set_title("SNN on FPGA\nwaiting ...", fontsize=10)          # two lines, so tight_layout leaves room
    fig.tight_layout()
    return plt, fig, ax, im, texts
 
 
def update_plot(plot, cm, correct, done, total, last_us):
    plt, fig, ax, im, texts = plot
    im.set_data(cm)
    im.set_clim(0, max(cm.max(), 1))
    for r in range(cm.shape[0]):
        for c in range(cm.shape[1]):
            texts[r][c].set_text(str(cm[r, c]))
            texts[r][c].set_color("white" if cm[r, c] > 0.5 * cm.max() else "black")
    ax.set_title(f"SNN on FPGA: {done}/{total} windows\n"
                 f"accuracy {100 * correct / done:.1f} %, last inference {last_us} us", fontsize=10)
    plt.pause(0.001)                                           # let the window redraw
 
 
# ============================================================
# 3) Main test
# ============================================================
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True, help="serial port, e.g. COM5 (Windows) or /dev/ttyUSB1 (Linux)")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--filter", default="iir", choices=["raw", "fir", "iir"])
    ap.add_argument("--threshold", type=float, default=P.DELTA_THRESHOLD)
    ap.add_argument("--split", default="test", choices=["train", "val", "test"])
    ap.add_argument("--repeat", type=int, default=1, help="send every window this many times")
    ap.add_argument("--no-plot", action="store_true", help="no live confusion-matrix window")
    args = ap.parse_args()
 
    # --- same preprocessing as in training -> spike windows of the chosen split
    data = P.prepare(args.filter, threshold=args.threshold)
    X, y, _ = data[args.split]
    words = E.pack_spikes(X)                                   # (N, T) uint16, bit k = input neuron k
 
    # --- expected answer = Python integer model (bit-exact with the HLS code)
    wpath = E.OUT_DIR / f"snn_{args.filter}_th{args.threshold}.pt"
    Q = E.quantise(*E.load_weights(wpath))
    exp_scores, _, _ = E.int_forward(X, Q)
    exp_pred = exp_scores.argmax(1)
 
    import serial                                              # pip install pyserial
    print(f"\nOpening {args.port} at {args.baud} baud ...")
    with serial.Serial(args.port, args.baud, timeout=0.5) as ser:
        time.sleep(0.2)
        ser.reset_input_buffer()                               # drop old text from the board
 
        n_cls = len(P.CLASSES)
        cm = np.zeros((n_cls, n_cls), int)
        correct = pred_mismatch = score_mismatch = 0
        board_us, roundtrip_ms = [], []
        plot = None if args.no_plot else setup_plot(P.CLASSES)
 
        for rep in range(args.repeat):
            for n in range(len(words)):
                t0 = time.perf_counter()
                send_window(ser, words[n])
                pred, time_us, scores = receive_result(ser)
                roundtrip_ms.append(1000 * (time.perf_counter() - t0))
                board_us.append(time_us)
 
                if rep == 0:                                   # accuracy: count every window once
                    correct += int(pred == y[n])
                    if 0 <= pred < n_cls:
                        cm[y[n], pred] += 1
                    if plot:
                        update_plot(plot, cm, correct, n + 1, len(words), time_us)
                pred_mismatch += int(pred != exp_pred[n])
                score_mismatch += int(not np.array_equal(scores, exp_scores[n]))
            print(f"  run {rep + 1}/{args.repeat} done")
 
    # --- results
    N, runs = len(words), len(board_us)
    b, r = np.array(board_us, float), np.array(roundtrip_ms)
    print(f"\n===== SNN IMU UART replay test ({args.filter}, threshold {args.threshold}, {args.split}) =====")
    print(f"Windows             : {N}   (sent {runs} times in total)")
    print(f"Accuracy            : {correct} / {N}  ({100 * correct / N:.1f} %)")
    print(f"Pred. vs Python int : {pred_mismatch} mismatches")
    print(f"Score vs Python int : {score_mismatch} windows differ")
    print(f"Inference on board  : mean {b.mean():.1f} us, std {b.std():.1f}, min {b.min():.0f}, max {b.max():.0f}  (n = {runs})")
    print(f"PC round trip       : mean {r.mean():.1f} ms, std {r.std():.1f}, min {r.min():.1f}, max {r.max():.1f}  "
          f"(UART transfer + inference)")
 
    print("\nConfusion matrix (rows = true, cols = predicted)")
    print(" " * 10 + "".join(f"{c:>9}" for c in P.CLASSES))
    for i, c in enumerate(P.CLASSES):
        print(f"{c:>10}" + "".join(f"{v:9d}" for v in cm[i]))
 
    if pred_mismatch == 0 and score_mismatch == 0:
        print("\nPASS: FPGA is bit-exact with the Python integer model.")
    else:
        print("\nFAIL: FPGA differs from the Python integer model "
              "(was the FPGA built with the same --filter and --threshold?).")pytho
 
    if plot:                                                   # keep the window open at the end
        png = E.OUT_DIR / f"cm_fpga_{args.filter}_{args.split}.png"
        plot[1].savefig(png, dpi=150)
        print(f"\nsaved   : {png}   (close the plot window to end)")
        plot[0].ioff()
        plot[0].show()
 
 
if __name__ == "__main__":
    main()