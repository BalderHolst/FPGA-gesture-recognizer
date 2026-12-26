# FPGA gesture recognizer

Recognizes hand gestures from an IMU on a PYNQ-Z2 board. A CNN and a spiking neural network (SNN) run in the programmable logic. Each has a version for raw, FIR-filtered and IIR-filtered data. The board swaps the network and the filter while it runs, using partial reconfiguration (DFX).

- **Classes:** circle, square, triangle, stroke, idle
- **Input:** 208 samples (2 s at 104 Hz) from 6 channels: accelerometer and gyroscope, X/Y/Z
- **Results:** [Summary/project-summary.pdf](Summary/project-summary.pdf)

## UART interface

Open the board's serial port at 115200 baud, for example `/dev/ttyUSB1`. End commands with Enter.

| Command | Function |
|---|---|
| `ping` | Check the connection |
| `CNN RAW`, `CNN FIR`, `CNN IIR`, `SNN RAW`, `SNN FIR`, `SNN IIR` | Load a network |
| `infer-imu` | Classify live IMU data, 10 times per second, with the matching filter |
| `STOP` | Stop live classification |
| `IMU RAW`, `IMU FIR`, `IMU IIR`, `IMU STOP` | Load a filter and print the samples, or stop |
| `infer-upload 208` | Classify a window sent by the PC (used by `run_test_data.py`) |
| `TIMING [n]` | Time each step of `n` live predictions |
| `TIMING DFX [n]` | Time `n` swaps between CNN and SNN |
| `SAMPLE TEST` | Check the 104 Hz sampling and the lost-sample counter |
| `BRAM TEST` | Show that new IMU samples arrive in the BRAM |

Each prediction is printed as:

```text
<model> <filter> <class index> <class> <five scores> seq=<number> time_ms=<time>
CNN RAW 4 idle -1332 -3036 -4015 1492 3171 seq=2 time_ms=9055
```

The SNN scores are printed as `-`, because they cannot be read from the hardware.

## Where to find the source files

| Part | Location |
|---|---|
| Recordings and recording tool | `IMU_recorder/` |
| Board program used for recording | `vitis_IMU_printer_code/helloworld.c` |
| Train/validation/test split and augmentation | `Data_augment/augment_data.py` |
| Low-pass filters in Python | `Filters/` |
| CNN: training, weights, exported headers | `train_CNN/` (`models/`, `hls_export/`) |
| SNN: training, spike encoding, weights, exported headers | `train_SNN/` (`models/`, `hls_export/`) |
| CNN hardware (HLS) and testbench | `CNN_vitis/` |
| SNN hardware (HLS) and testbench | `SNN_vitis/` |
| SNN IP cores, ready to use | `SNN_Test/ip/` |
| Placeholder cores for unused AXI ports (HLS) | `vivado_MAIN/hls/` |
| IMU reader IP core (SPI) | `IMU_vivado/IMU_READER_IP/`, sources in `src/` |
| IIR filter, raw-data converter, BRAM writer (VHDL) | `IMU_vivado/*.vhd` |
| Pin and DFX constraints | `vivado_MAIN/constraints/` |
| Block diagrams | `vivado_main_blkdiagram/` |
| Board application | `vitis_MAIN_application/` |
| Partial bitstreams | `vitis_MAIN_application/partial_bitstreams/` |
| Board tests and measured results | `UART_uploader/` |

The FIR filter has no source file. It is the Xilinx FIR Compiler IP, with the settings listed in step 4.

## Block diagrams

The main design. `CNN_RAW_0` is the network partition and `MANY_IIR_0` is the IMU filter partition. The names come from the first modules used, but each partition can hold any of its modules.

![Main block design](vivado_main_blkdiagram/main.png)

| Network partition | RAW | FIR | IIR |
|---|---|---|---|
| CNN | [CNN_RAW](vivado_main_blkdiagram/CNN_RAW.png) | [CNN_FIR](vivado_main_blkdiagram/CNN_FIR.png) | [CNN_IIR](vivado_main_blkdiagram/CNN_IIR.png) |
| SNN | [SNN_RAW](vivado_main_blkdiagram/SNN_RAW.png) | [SNN_FIR](vivado_main_blkdiagram/SNN_FIR.png) | [SNN_IIR](vivado_main_blkdiagram/SNN_IIR.png) |
| **Filter partition** | [MANY_NONE](vivado_main_blkdiagram/MANY_NONE.png) | [MANY_FIR](vivado_main_blkdiagram/MANY_FIR.png) | [MANY_IIR](vivado_main_blkdiagram/MANY_IIR.png) |

The CNN and SNN modules in a partition need identical ports. The SNN modules therefore contain `dummy_snn`, which takes the place of the CNN's ports, and the CNN modules contain `dummy_gmem`, which takes the place of the SNN's port:

![CNN module](vivado_main_blkdiagram/CNN_RAW.png)
![SNN module](vivado_main_blkdiagram/SNN_RAW.png)

The same folder has every diagram as a PDF.

## Requirements

- PYNQ-Z2 board (`xc7z020clg400-1`) and an LSM6DSO32 IMU connected to PMODB (pins in `vivado_MAIN/constraints/pins.xdc`)
- Vivado and Vitis 2026.1
- Python 3.10 or newer and [uv](https://docs.astral.sh/uv/)

Install the Python packages from the repository root:

```sh
uv sync
```

## Build

The trained weights, SNN cores and partial bitstreams are in the repository. To change only the board application, go to step 5; you need the exported hardware (`.xsa`) from step 4.

### 1. Record gestures (optional)

Run `vitis_IMU_printer_code/helloworld.c` on the board, then:

```sh
uv run python IMU_recorder/monitor.py /dev/ttyUSB1
```

Keys 1 to 5 start a recording of circle, square, triangle, stroke and idle. The files are saved in `IMU_recorder/recordings/<class>/`.

### 2. Split the data and train

```sh
uv run python Data_augment/augment_data.py
```

This writes `Data_augment/data_split/`, which is not stored in git. The fixed seed gives the same split every time.

Then run all cells of these notebooks, in this order:

1. `train_SNN/train_SNNs.ipynb`
2. `train_CNN/train_CNNs.ipynb` (it checks that its test windows match those of the SNN)

They export the weights and normalization constants to `hls_export/` and the test windows to `test_signals/`.

### 3. Build the HLS cores

Create one Vitis HLS component per row, for part `xc7z020clg400-1`, with *IP catalog* as the output format. Run synthesis and package each one.

| IP name | Source | Top function | Include path | Clock |
|---|---|---|---|---|
| `CNN_RAW` | `CNN_vitis/cnn_vitis.cpp`, `.h` | `hls_network` | `train_CNN/hls_export/raw` | 8 ns |
| `CNN_FIR` | same | `hls_network` | `train_CNN/hls_export/fir` | 8 ns |
| `CNN_IIR` | same | `hls_network` | `train_CNN/hls_export/iir` | 8 ns |
| `dummy_gmem` | `vivado_MAIN/hls/dummy_gmem.cpp` | `dummy_gmem` | none | default |
| `dummy_snn` | `vivado_MAIN/hls/dummy_snn.cpp` | `dummy_snn` | none | default |

Set the IP name with `package.ip.name`. The shorter clock period leaves timing margin; the design runs at 100 MHz.

`SNN_Test/ip/` already has the cores `SNN_RAW`, `SNN_FIR` and `SNN_IIR` with the current weights. After retraining the SNN, build them again from `SNN_vitis/snn_imu.cpp` and `.h`: top function `snn_imu`, include path `train_SNN/hls_export/<raw|fir|iir>`, clock 10 ns. Check that the register addresses still match `vitis_MAIN_application/app_config.h`.

### 4. Build the hardware in Vivado

1. Create a project for the PYNQ-Z2 and enable **Tools > Enable Dynamic Function eXchange**.
2. Add the IP repositories: `IMU_vivado/`, `SNN_Test/ip/` and the output of step 3.
3. Add the VHDL files in `IMU_vivado/` and both files in `vivado_MAIN/constraints/`.
4. Draw the nine module block designs and the main design as shown in the diagrams. In the main design, add `CNN_RAW` and `MANY_NONE` as block design containers with DFX enabled, name them `CNN_RAW_0` and `MANY_IIR_0`, and add the other modules as alternatives. The constraints depend on these two names.
5. Use these settings:

   | Block | Setting |
   |---|---|
   | Zynq PS | FCLK0 100 MHz, UART0, M_AXI_GP0 and S_AXI_HP0 enabled |
   | AXI GPIO | 3 outputs: bit 0 decouples the network, bit 1 releases its reset, bit 2 enables the IMU reader |
   | Block memory | True dual port. Port A: AXI BRAM controller. Port B: BRAM writer |
   | FIR Compiler | The 31 coefficients from `design_fir_lowpass(104, 8, 31)` in `Filters/`, 16 bits with 15 fractional bits, 32-bit output, 100 MHz clock, 0.000104 MHz sample rate, active-low reset |

6. Set the addresses:

   | Address | Range | Block |
   |---|---|---|
   | `0x4000_0000` | 64K | Network, `s_axi_control` |
   | `0x4001_0000` | 64K | Network, `s_axi_control_r` |
   | `0x4002_0000` | 8K | BRAM, for both the PS and the network's `m_axi_gmem` |
   | `0x4120_0000` | 64K | AXI GPIO |

7. In the DFX wizard, create these configurations. `child_0` to `child_4` are child runs of `impl_1`.

   | Run | Network | IMU filter |
   |---|---|---|
   | `impl_1` | `CNN_RAW` | `MANY_NONE` |
   | `child_0_impl_1` | `CNN_FIR` | `MANY_FIR` |
   | `child_1_impl_1` | `CNN_IIR` | `MANY_IIR` |
   | `child_2_impl_1` | `SNN_RAW` | `MANY_NONE` |
   | `child_3_impl_1` | `SNN_FIR` | `MANY_FIR` |
   | `child_4_impl_1` | `SNN_IIR` | `MANY_IIR` |

8. Enable *Post-Route Phys Opt Design* for `impl_1`, then generate the bitstreams of all six runs.
9. Open `impl_1` and export the hardware with the bitstream (`.xsa`).

If the child runs fail with routing errors (`Route 35-2`), check that `HD.PARTPIN_RANGE` in `dfx.xdc` was applied. It keeps the network's control pins away from the edge of the partition.

### 5. Build the board application in Vitis

1. After a new Vivado build, convert the partial bitstreams to headers. This needs `bootgen` (from Vitis) and `xxd`:

   ```sh
   cd vitis_MAIN_application/partial_bitstreams
   ./import_bin_files.sh <vivado_project>/assign3_vivado.runs .
   ./bin2h.sh
   ```

   The full and partial bitstreams must come from the same Vivado build.
2. Create a platform from the `.xsa`: standalone, `ps7_cortexa9_0`.
3. Create an empty application on that platform. Add the source file `vitis_MAIN_application/helloworld.cpp` and these include directories:
   - `vitis_MAIN_application`
   - `train_CNN/hls_export`
   - `train_SNN/hls_export`
4. Build it and run it on the board over JTAG.

## Test on the board

```sh
uv run python UART_uploader/run_test_data.py --port /dev/ttyUSB1        # all test windows, all six networks
uv run python UART_uploader/run_test_data.py --port /dev/ttyUSB1 -n 5   # quick check
uv run python UART_uploader/measure_timing.py --port /dev/ttyUSB1       # step and reconfiguration times
```

A full test takes about 10 minutes. The scripts overwrite earlier results unless you pass other output files; see `--help`.
