# Filter specification for the block design

The filters must compute **exactly what was used in training** (`imu_pipeline.py`),
otherwise the normalisation values and the trained networks do not fit the live data.
Source of the exact values: `SNN_Test/hls_export/<fir|iir>/snn_imu_preproc.h` (`FILT_B`, `FILT_A`).

---

## 1. Overview

| | raw | FIR | IIR |
|---|---|---|---|
| Type | no filter | low-pass, window method (Hamming) | low-pass, Butterworth |
| Cutoff | – | 8 Hz (−6 dB) | 8 Hz (−3 dB) |
| Order / taps | – | order 30, **31 taps** | **order 2** |
| Multiplications per sample and channel | 0 | 31 (16 using symmetry) | 5 |
| State per channel | 0 | 30 old inputs | 2 old inputs + 2 old outputs |
| Delay | 0 | **15 samples = 144 ms** | **≈ 3 samples = 28 ms** |
| DC gain | 1 | 1 | 1 |

---

## 2. Input and output

| Item | Value |
|---|---|
| Channels | 6, order `ax, ay, az, gx, gy, gz` (each channel filtered separately with the same filter) |
| Input format | raw **int16** from the LSM6DSO32 (acc ±4 g → 1 g ≈ 8192) |
| Sampling rate | **104 Hz** |
| Output format | **same units as the input** (gain 1). If fixed point is used inside, scale back at the end. |
| Mode switch | register written by the ARM: `0 = raw`, `1 = FIR`, `2 = IIR` |

---

## 3. FIR filter

`y[n] = Σ_{k=0..30} b[k] · x[n−k]`  (coefficients are symmetric: `b[k] = b[30−k]`)

| k | float | Q1.15 (× 32768) |
|---|---|---|
| 0, 30 | 0.0013919129 | 46 |
| 1, 29 | 0.0009479429 | 31 |
| 2, 28 | 0.0000000000 | 0 |
| 3, 27 | −0.0020613991 | −68 |
| 4, 26 | −0.0055091261 | −181 |
| 5, 25 | −0.0097590064 | −320 |
| 6, 24 | −0.0131075160 | −430 |
| 7, 23 | −0.0129305690 | −424 |
| 8, 22 | −0.0063757868 | −209 |
| 9, 21 | 0.0086282034 | 283 |
| 10, 20 | 0.0323844552 | 1061 |
| 11, 19 | 0.0628455633 | 2059 |
| 12, 18 | 0.0957167358 | 3136 |
| 13, 17 | 0.1253022918 | 4106 |
| 14, 16 | 0.1458910573 | 4781 |
| 15 (centre) | 0.1532704819 | 5022 |

* Sum of float coefficients = 1.0. Sum of Q1.15 values = 32764 (DC gain 0.99988, rounding).
* Fixed point: int16 input × Q1.15 coefficient = 32-bit products; sum of 31 products needs
  ≤ 37 bits → use a **≥ 40-bit accumulator**, then shift right by 15 (with rounding).

---

## 4. IIR filter

`y[n] = b0·x[n] + b1·x[n−1] + b2·x[n−2] − a1·y[n−1] − a2·y[n−2]`

| | float | Q2.14 (× 16384) |
|---|---|---|
| b0 | 0.0431067313 | 706 |
| b1 | 0.0862134627 | 1413 |
| b2 | 0.0431067313 | 706 |
| a0 | 1.0 | 16384 |
| a1 | −1.3329069547 | −21838 |
| a2 | 0.5053338800 | 8279 |

* `a1 = −1.33` needs **2 integer bits** → Q2.14 (or more fractional bits, e.g. Q2.30 in 32 bit).
* Stability: poles at |z| = 0.711 (float) and 0.711 (Q2.14) → **stable**, DC gain 1.0 in both.
* Keep `y[n−1]`, `y[n−2]` with **extra fractional bits** (not rounded to int16), otherwise
  the feedback adds rounding noise. Accumulator ≥ 40 bits.
* Check: no overflow for full-scale input steps (±32767).

---

## 5. Rules so that it matches training

1. **Causal:** only current and past samples.
2. **Start state:** in training the filter state was initialised with the **first sample**
   (steady state, `lfilter_zi · x[0]`), so there is no jump at the start.
   Live the filter runs continuously, so this only matters after power-up:
   either initialise the same way or ignore the first ≈ 0.5 s.
3. **Continuous state:** keep the state from sample to sample; reset it only when a new,
   unrelated recording/stream starts.
4. **Same filter for CNN and SNN:** check that the CNN was trained with these coefficients too.
5. **Order in the system:** filter → normalisation → window → CNN input / SNN spike encoding.

---

## 6. Interface to the ARM (to be defined by the filter team)

* How does the ARM get the filtered samples? (AXI-Lite register, BRAM, AXI-Stream + DMA)
* How does the ARM know a new sample is ready? (status bit or interrupt per sample)
* Address of the mode register (raw / FIR / IIR).

---

## 7. Verification

* Compare the fixed-point output with the float output from Python for the **same recording**
  (max. difference in LSB, no overflow, IIR stays stable).
* Report resource use (LUT, FF, DSP, BRAM) and timing of the filter block **separately** from the networks.
