# SNN prep kit – IMU hand-gesture recognition

## Files
| File | What it does |
|---|---|
| `imu_pipeline.py` | Data side: synthetic IMU gestures (sine/cosine based), FIR/IIR filter, normalisation, 2 s windows, delta spike encoding. **Tested.** |
| `snn_imu_train.py` | Streaming SNN (snnTorch): training, test metrics, confusion matrices, spike counts, threshold trade-off. **Not run yet** (needs PyTorch). |

## Setup
```
pip install numpy scipy matplotlib torch snntorch
python imu_pipeline.py            # self-test of the data pipeline
python snn_imu_train.py --quick   # 3 epochs, checks that everything runs
python snn_imu_train.py           # full run (raw / FIR / IIR + threshold sweep)
```
Results go to `snn_imu_out/`: `cm_*.png`, `history_*.csv`, `snn_*.pt`, `tradeoff_threshold.png`, `results.json`.

## Pipeline
```
IMU 6 channels @100 Hz → filter (raw | FIR 31 taps | IIR Butterworth 2nd order, 8 Hz)
 → normalise (mean/std from TRAIN only) → 2 s window (200 samples)
 → delta encoding: 6 channels × ON/OFF = 12 spike inputs, 1 time step per sample
 → SNN: 12 → 64 LIF (beta 0.95) → 5 leaky outputs → mean membrane over time = class
```

## Design decisions (answers to our notes)
- **Small leak, remember last samples:** beta = 0.95 means the neuron keeps 95 % of its voltage per step. Memory ≈ 1/(1−beta) = 20 samples = 0.2 s. Higher beta = longer memory.
- **6 inputs:** the 6 sensor channels (ax, ay, az, gx, gy, gz) become 12 input neurons: one ON spike when a signal rises by the threshold, one OFF spike when it falls.
- **One sample at a time ("one pixel at a time"):** yes. Each time step gets exactly one IMU sample. The neuron states carry the history, so the network never needs the full window in memory. This suits live streaming from the sensor and the FPGA (only the neuron states are stored).
- **Readout:** output neurons do not spike; their membrane is averaged over the whole window → one score per class.
- **Fair comparison:** same splits, same normalisation, model chosen on validation accuracy only, test set touched once.

## Replace synthetic data with real recordings
In `imu_pipeline.py`, replace `make_synthetic_dataset()` with a CSV loader that returns the same list of dicts:
`data (N,6)`, `label`, `cls`, `user`, `session`, `rec_id`, `g_start`, `g_end` (gesture start/end sample).
Everything else stays the same.
