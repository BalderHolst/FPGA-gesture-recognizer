#!/usr/bin/env python3
"""
Streaming SNN for IMU gesture windows (snnTorch, surrogate-gradient training).

Input : signed delta spikes, 12 input neurons (6 channels x ON/OFF),
        ONE time step per IMU sample (T = 200 steps for a 2 s window at 100 Hz)
Net   : 12 -> HIDDEN LIF (leak beta, threshold 1, reset by subtraction)
           -> 5 leaky output neurons (no spikes, no reset)
Readout (temporal): class score = mean output membrane potential over all T steps

Runs all three filter conditions (raw / FIR / IIR), selects the model by
validation accuracy only, and reports test accuracy, per-class precision/recall,
confusion matrices, spike activity and a threshold trade-off.

    python snn_imu_train.py            # full run
    python snn_imu_train.py --quick    # fast smoke test (few epochs)
"""

import argparse
import csv
import json
from pathlib import Path

import numpy as np
import torch
import torch.nn as nn
import snntorch as snn
from snntorch import surrogate
import matplotlib.pyplot as plt

import imu_pipeline as P

# ============================================================
# CONFIGURATION
# ============================================================
HIDDEN = 64
BETA_HIDDEN = 0.95     # leak per step: memory time constant ~ 1/(1-beta) = 20 steps = 0.2 s
BETA_OUT = 0.98        # output integrates longer (~0.5 s)
EPOCHS = 40
BATCH = 32
LR = 2e-3
SEED = 42
FILTERS = ["raw", "fir", "iir"]
SWEEP_FILTER = "iir"                       # filter used for the threshold trade-off
SWEEP_THRESHOLDS = [0.15, 0.3, 0.5, 0.8]   # delta-encoding thresholds to compare
OUT = Path(__file__).resolve().parent / "snn_imu_out"


# ============================================================
# MODEL
# ============================================================
class StreamingSNN(nn.Module):
    """One input sample per time step; neuron state = the network's memory."""

    def __init__(self, n_in=12, hidden=HIDDEN, n_out=len(P.CLASSES)):
        super().__init__()
        grad = surrogate.fast_sigmoid(slope=25)
        self.fc1 = nn.Linear(n_in, hidden)
        self.lif1 = snn.Leaky(beta=BETA_HIDDEN, threshold=1.0, spike_grad=grad,
                              reset_mechanism="subtract")
        self.fc2 = nn.Linear(hidden, n_out)
        self.out = snn.Leaky(beta=BETA_OUT, threshold=1.0, spike_grad=grad,
                             reset_mechanism="none")          # pure leaky integrator

    def forward(self, x):
        """x: (B, T, 12) float -> scores (B, 5), hidden spikes per window (B,)"""
        mem1 = self.lif1.init_leaky()
        mem2 = self.out.init_leaky()
        score = 0.0
        hid_spikes = torch.zeros(x.size(0), device=x.device)
        T = x.size(1)
        for t in range(T):
            spk1, mem1 = self.lif1(self.fc1(x[:, t]), mem1)
            _, mem2 = self.out(self.fc2(spk1), mem2)
            score = score + mem2
            hid_spikes += spk1.sum(dim=1)
        return score / T, hid_spikes


# ============================================================
# TRAIN / EVAL
# ============================================================
def to_tensor(X, y):
    return torch.from_numpy(X.astype(np.float32)), torch.from_numpy(y.astype(np.int64))


@torch.no_grad()
def evaluate(model, X, y):
    model.eval()
    scores, hid = [], []
    for i in range(0, len(X), 128):
        s, h = model(X[i:i + 128])
        scores.append(s)
        hid.append(h)
    pred = torch.cat(scores).argmax(1)
    return (pred == y).float().mean().item(), pred.numpy(), torch.cat(hid).numpy()


def train_one(data, epochs, tag):
    torch.manual_seed(SEED)
    np.random.seed(SEED)
    Xtr, ytr = to_tensor(*data["train"][:2])
    Xva, yva = to_tensor(*data["val"][:2])
    model = StreamingSNN()
    opt = torch.optim.Adam(model.parameters(), lr=LR)
    loss_fn = nn.CrossEntropyLoss()
    best = (-1.0, None, 0)
    hist = []
    for ep in range(1, epochs + 1):
        model.train()
        perm = torch.randperm(len(Xtr))
        tot, correct = 0.0, 0
        for i in range(0, len(Xtr), BATCH):
            idx = perm[i:i + BATCH]
            score, _ = model(Xtr[idx])
            loss = loss_fn(score, ytr[idx])
            opt.zero_grad()
            loss.backward()
            opt.step()
            tot += loss.item() * len(idx)
            correct += (score.argmax(1) == ytr[idx]).sum().item()
        va_acc, _, _ = evaluate(model, Xva, yva)
        hist.append((ep, tot / len(Xtr), correct / len(Xtr), va_acc))
        if va_acc > best[0]:          # model selection on VALIDATION only
            best = (va_acc, {k: v.clone() for k, v in model.state_dict().items()}, ep)
        print(f"[{tag}] epoch {ep:02d}  loss {tot / len(Xtr):.3f}  train {correct / len(Xtr):.3f}  val {va_acc:.3f}")
    model.load_state_dict(best[1])
    return model, hist, best[2]


def per_class(cm):
    prec = np.diag(cm) / np.maximum(cm.sum(0), 1)
    rec = np.diag(cm) / np.maximum(cm.sum(1), 1)
    return prec, rec


def plot_cm(cm, title, path):
    n = len(P.CLASSES)
    pct = cm / np.maximum(cm.sum(1, keepdims=True), 1) * 100
    fig, ax = plt.subplots(figsize=(1.5 * n + 2, 1.2 * n + 2))
    im = ax.imshow(pct, cmap="Blues", vmin=0, vmax=100)
    ax.set_xticks(range(n), P.CLASSES, rotation=30, ha="right")
    ax.set_yticks(range(n), P.CLASSES)
    ax.set_xlabel("Predicted class")
    ax.set_ylabel("True class")
    for i in range(n):
        for j in range(n):
            ax.text(j, i, f"{cm[i, j]}\n{pct[i, j]:.0f}%", ha="center", va="center",
                    color="white" if pct[i, j] > 55 else "black", fontsize=9)
    ax.set_title(f"{title}\nAccuracy {100 * np.trace(cm) / max(cm.sum(), 1):.1f}% ({np.trace(cm)}/{cm.sum()})")
    fig.colorbar(im, ax=ax, label="% of true class")
    fig.tight_layout()
    fig.savefig(path, dpi=200)
    plt.close(fig)


def run_condition(filter_name, threshold, epochs, save=True):
    data = P.prepare(filter_name, threshold=threshold)
    tag = f"{filter_name}_th{threshold}"
    model, hist, best_ep = train_one(data, epochs, tag)
    Xte, yte = to_tensor(*data["test"][:2])
    acc, pred, hid = evaluate(model, Xte, yte)
    n = len(P.CLASSES)
    cm = np.zeros((n, n), int)
    for t, p in zip(yte.numpy(), pred):
        cm[t, p] += 1
    prec, rec = per_class(cm)
    in_spk = Xte.sum(dim=(1, 2)).numpy()
    # operation-count convention: one synaptic operation (SynOp) = one weight added
    # because of one incoming spike. Input layer: in_spikes * HIDDEN, hidden layer: hid_spikes * 5
    synops = in_spk * HIDDEN + hid * n
    res = dict(filter=filter_name, threshold=threshold, best_epoch=best_ep,
               val_acc=max(h[3] for h in hist), test_acc=acc,
               input_spikes=float(in_spk.mean()), hidden_spikes=float(hid.mean()),
               input_activity_pct=float(100 * in_spk.mean() / (Xte.shape[1] * Xte.shape[2])),
               hidden_activity_pct=float(100 * hid.mean() / (Xte.shape[1] * HIDDEN)),
               synops=float(synops.mean()),
               filter_delay_ms=1000 * data["filter"].delay_samples / P.FS,
               precision=dict(zip(P.CLASSES, prec.round(3).tolist())),
               recall=dict(zip(P.CLASSES, rec.round(3).tolist())))
    if save:
        OUT.mkdir(exist_ok=True)
        plot_cm(cm, f"SNN ({filter_name}, threshold {threshold}) - test set", OUT / f"cm_{tag}.png")
        torch.save(model.state_dict(), OUT / f"snn_{tag}.pt")
        np.save(OUT / f"norm_{filter_name}.npy", np.stack([data["mean"], data["std"]]))
        with open(OUT / f"history_{tag}.csv", "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["epoch", "train_loss", "train_acc", "val_acc"])
            w.writerows(hist)
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true", help="few epochs, smoke test")
    ap.add_argument("--no-sweep", action="store_true", help="skip the threshold trade-off")
    args = ap.parse_args()
    epochs = 3 if args.quick else EPOCHS
    OUT.mkdir(exist_ok=True)

    # 1) three filter conditions (raw / FIR / IIR), same splits and protocol
    results = [run_condition(f, P.DELTA_THRESHOLD, epochs) for f in FILTERS]

    # 2) trade-off: encoding threshold vs accuracy and activity (validation-based choice)
    sweep = []
    if not args.no_sweep:
        for th in SWEEP_THRESHOLDS:
            sweep.append(run_condition(SWEEP_FILTER, th, max(epochs // 2, 2), save=False))
        fig, ax1 = plt.subplots(figsize=(7, 4.5))
        ths = [r["threshold"] for r in sweep]
        ax1.plot(ths, [100 * r["val_acc"] for r in sweep], "o-", lw=2, label="validation accuracy")
        ax1.set_xlabel("delta threshold (std units)")
        ax1.set_ylabel("validation accuracy [%]")
        ax2 = ax1.twinx()
        ax2.plot(ths, [r["input_spikes"] for r in sweep], "s--", color="tab:red", lw=2, label="input spikes / window")
        ax2.set_ylabel("input spikes per window")
        ax1.set_title(f"SNN trade-off: encoding threshold ({SWEEP_FILTER})")
        fig.legend(loc="lower left", bbox_to_anchor=(0.12, 0.15))
        fig.tight_layout()
        fig.savefig(OUT / "tradeoff_threshold.png", dpi=200)
        plt.close(fig)

    with open(OUT / "results.json", "w") as f:
        json.dump({"conditions": results, "threshold_sweep": sweep,
                   "config": dict(HIDDEN=HIDDEN, BETA_HIDDEN=BETA_HIDDEN, BETA_OUT=BETA_OUT,
                                  EPOCHS=epochs, LR=LR, BATCH=BATCH, FS=P.FS, WINDOW=P.WINDOW,
                                  DELTA_THRESHOLD=P.DELTA_THRESHOLD)}, f, indent=2)

    print("\n================ SNN RESULTS (test set) ================")
    print(f"{'filter':<6}{'test acc':>10}{'in spikes':>11}{'hid spikes':>12}{'SynOps':>10}{'delay ms':>10}")
    for r in results:
        print(f"{r['filter']:<6}{100 * r['test_acc']:>9.1f}%{r['input_spikes']:>11.0f}"
              f"{r['hidden_spikes']:>12.0f}{r['synops']:>10.0f}{r['filter_delay_ms']:>10.0f}")
    if sweep:
        print("\nThreshold trade-off (" + SWEEP_FILTER + "):")
        for r in sweep:
            print(f"  threshold {r['threshold']:<5} val {100 * r['val_acc']:5.1f}%  input spikes {r['input_spikes']:6.0f}")
    print(f"\nOutputs: {OUT}")


if __name__ == "__main__":
    main()
