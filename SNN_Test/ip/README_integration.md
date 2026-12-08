# SNN accelerator – integration guide

For whoever builds the combined system (filters + CNN + SNN, DFX) on the integration laptop.
Everything referred to here is in `SNN_Test/` in the repo.

---

## 1. What you get

| Folder / file | Content |
|---|---|
| `ip/snn_iir/` | packaged HLS IP, SNN trained on **IIR**-filtered data (used for the live demo) |
| `ip/snn_raw/` | packaged HLS IP, SNN trained on **raw** data |
| `ip/snn_fir/` | packaged HLS IP, SNN trained on **FIR**-filtered data |
| `hls_src/` | HLS code: `snn_imu.cpp`, `snn_imu.h`, testbench `snn_imu_tb.cpp` (same for all variants) |
| `hls_export/<raw\|fir\|iir>/` | per variant: `snn_imu_weights.h`, `snn_imu_testdata.h`, `snn_imu_preproc.h` |
| `ps_app/helloworld.c` | board program: self-test + UART replay mode |
| `uart_test.py` | PC side of the UART replay test (sends test windows, checks the answers) |
| `export_fpga.py` | regenerates `hls_export/` after a new training |

In Vivado, add the folders under `ip/` via **Settings → IP → Repository**.

---

## 2. The IP in short

* 12 binary inputs (6 IMU channels × ON/OFF) → 64 LIF neurons → 5 output neurons, T = 208 time steps (2 s at 104 Hz)
* Integer only (int16 weights, int32 membranes, 64-bit scores), **0 DSP**
* Classes (index = prediction): `0 circle, 1 square, 2 triangle, 3 stroke, 4 idle`

### Interfaces (identical for all three variants)

| Port | Type | Details |
|---|---|---|
| `s_axi_control` | AXI4-Lite slave | 32-bit data, 7-bit address; start/done, spike pointer, prediction, scores |
| `m_axi_gmem` | AXI4 master, **read only** | 16-bit data, 64-bit address; reads the 208 spike words in one burst |
| `ap_clk`, `ap_rst_n` | clock / reset | built and timed for **100 MHz** |
| `interrupt` | output | optional (the test program polls instead) |

### Register map (`s_axi_control`)

| Offset | Name | Meaning |
|---|---|---|
| 0x00 | CTRL | bit 0 start, bit 1 done, bit 2 idle |
| 0x10 / 0x14 | spikes (low / high) | address of the spike buffer as seen by the IP |
| 0x1c | pred_r | predicted class (0–4) |
| 0x40 … | scores | 5 × 64-bit scores (summed output membranes) |

---

## 3. Block design: what must be connected

```
PS7 M_AXI_GP0 ──► SmartConnect ──┬──► snn s_axi_control
                                 └──► AXI BRAM Controller (8 KB) ──► Block Memory Generator
snn m_axi_gmem ──► SmartConnect ──────► same AXI BRAM Controller
```

* The PS **writes** the spike words into the AXI BRAM, the IP **reads** them over `m_axi_gmem`.
* **Address Editor:** the BRAM must be at **`0x4000_0000`** in the address space of the PS *and* of `snn/m_axi_gmem`
  (the test program uses `SPIKE_BUF_ADDR 0x40000000`).
* ⚠️ Known pitfall: if `m_axi_gmem` can only reach the BRAM but the program writes the spikes to DDR (or the other way round),
  the IP reads zeros and **always predicts "circle"**. Check that both sides see the same buffer.
* Clock: 100 MHz FCLK, same reset as the other AXI IPs.

---

## 4. Testing on the board

1. Vitis application: `ps_app/helloworld.c` + **`snn_imu_testdata.h` from `hls_export/<variant>/`**.
   The test data must match the IP that is loaded (raw IP ↔ raw test data, IIR IP ↔ IIR test data).
2. If the base address is not found, open `xparameters.h`, search for `SNN_IMU` and set `SNN_BASEADDR` in `helloworld.c`.
3. Run. The program first runs a **self-test** over all test windows (printed on UART, 115200 baud),
   then waits for windows from the PC (`python uart_test.py --port COMx`, close the serial monitor first).

### Expected results (test set, 206 windows)

| Variant | Accuracy | vs. Python integer model |
|---|---|---|
| IIR | 197/206 (95.6 %) | 0 prediction / 0 score mismatches → `PASS` |
| FIR | 194/206 (94.2 %) | 0 / 0 → `PASS` |
| raw | 197/206 (95.6 %) | 0 / 0 → `PASS` |

`PASS` means the FPGA is bit-exact with Python. If a variant gives `FAIL`, the wrong IP or the wrong test data is loaded.

### HLS results (100 MHz, xc7z020)

| Variant | Latency | BRAM | DSP | FF | LUT |
|---|---|---|---|---|---|
| IIR | 92,021 cycles ≈ 0.92 ms | 6 | 0 | 3352 | 3691 |
| FIR | 92,021 cycles ≈ 0.92 ms | 4 | 0 | 3380 | 3718 |
| raw | 92,021 cycles ≈ 0.92 ms | 13 | 0 | 3234 | 3617 |

Measured on the board (earlier build, same architecture): ≈ 896 µs per window, no variation between windows.

---

## 5. Notes for DFX

* All three variants have **exactly the same interface and register map** → they fit the same reconfigurable partition,
  and the same driver / software works for all of them.
* ⚠️ All three IPs have the **same name and version** (`snn_imu`, 1.0). Vivado cannot tell them apart if they are in the
  IP catalog at the same time and may silently use the same one for every RM. Give them different versions when packaging
  (`hls.package.ip.version`) or different top names (`-DSNN_TOP=snn_raw` + `hls.syn.top = snn_raw`, supported by the code).
* Size the partition for the largest variant (**raw: 13 BRAM**, ≈ 3.7 k LUT).
* Decouple **both** AXI interfaces (`s_axi_control` and `m_axi_gmem`) during reconfiguration.
* After each swap: reset the IP, run `XSnn_imu_Initialize` again, set the spike pointer, then run the self-test with the
  matching `snn_imu_testdata.h` → must print `PASS`. This proves the right RM is loaded.

---

## 6. For the live path (later)

`hls_export/<variant>/snn_imu_preproc.h` contains everything the PS needs to prepare live data **exactly like in training**:

1. filter (raw / FIR / IIR — must match the loaded variant)
2. normalise per channel: `(x - NORM_MEAN[k]) / NORM_STD[k]`, channel order `ax, ay, az, gx, gy, gz`, raw sensor units (±4 g, int16)
3. delta encoding with `DELTA_THRESHOLD`, reference = first sample of the window:
   `x - ref >= th` → ON spike, `ref += th`; `x - ref <= -th` → OFF spike, `ref -= th`
4. spike word per time step: **bit 2k = channel k ON, bit 2k+1 = channel k OFF**
5. collect 208 words → write to the BRAM → start the IP

---

## 7. Regenerating after a new training

```
python snn_imu_train.py          # trains raw, FIR, IIR
python export_fpga.py            # writes hls_export/raw|fir|iir
```

HLS components: one per variant, all with the sources from `hls_src/` and the CFLAG
`-I<path>/SNN_Test/hls_export/<variant>` (C synthesis + testbench). Do **not** put header files into `hls_src/`,
otherwise they are found before the `-I` folder.

Questions: Loisa (SNN).
