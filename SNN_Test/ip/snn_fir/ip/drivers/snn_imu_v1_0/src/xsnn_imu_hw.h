// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2026.1 (64-bit)
// Tool Version Limit: 2026.06
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// Copyright 2022-2026 Advanced Micro Devices, Inc. All Rights Reserved.
// 
// ==============================================================
// control
// 0x00 : Control signals
//        bit 0  - ap_start (Read/Write/COH)
//        bit 1  - ap_done (Read/COR)
//        bit 2  - ap_idle (Read)
//        bit 3  - ap_ready (Read/COR)
//        bit 7  - auto_restart (Read/Write)
//        bit 9  - interrupt (Read)
//        others - reserved
// 0x04 : Global Interrupt Enable Register
//        bit 0  - Global Interrupt Enable (Read/Write)
//        others - reserved
// 0x08 : IP Interrupt Enable Register (Read/Write)
//        bit 0 - enable ap_done interrupt (Read/Write)
//        bit 1 - enable ap_ready interrupt (Read/Write)
//        others - reserved
// 0x0c : IP Interrupt Status Register (Read/TOW)
//        bit 0 - ap_done (Read/TOW)
//        bit 1 - ap_ready (Read/TOW)
//        others - reserved
// 0x10 : Data signal of spikes
//        bit 31~0 - spikes[31:0] (Read/Write)
// 0x14 : Data signal of spikes
//        bit 31~0 - spikes[63:32] (Read/Write)
// 0x18 : reserved
// 0x1c : Data signal of pred_r
//        bit 31~0 - pred_r[31:0] (Read)
// 0x20 : Control signal of pred_r
//        bit 0  - pred_r_ap_vld (Read/COR)
//        others - reserved
// 0x40 ~
// 0x7f : Memory 'scores' (5 * 64b)
//        Word 2n   : bit [31:0] - scores[n][31: 0]
//        Word 2n+1 : bit [31:0] - scores[n][63:32]
// (SC = Self Clear, COR = Clear on Read, TOW = Toggle on Write, COH = Clear on Handshake)

#define XSNN_IMU_CONTROL_ADDR_AP_CTRL     0x00
#define XSNN_IMU_CONTROL_ADDR_GIE         0x04
#define XSNN_IMU_CONTROL_ADDR_IER         0x08
#define XSNN_IMU_CONTROL_ADDR_ISR         0x0c
#define XSNN_IMU_CONTROL_ADDR_SPIKES_DATA 0x10
#define XSNN_IMU_CONTROL_BITS_SPIKES_DATA 64
#define XSNN_IMU_CONTROL_ADDR_PRED_R_DATA 0x1c
#define XSNN_IMU_CONTROL_BITS_PRED_R_DATA 32
#define XSNN_IMU_CONTROL_ADDR_PRED_R_CTRL 0x20
#define XSNN_IMU_CONTROL_ADDR_SCORES_BASE 0x40
#define XSNN_IMU_CONTROL_ADDR_SCORES_HIGH 0x7f
#define XSNN_IMU_CONTROL_WIDTH_SCORES     64
#define XSNN_IMU_CONTROL_DEPTH_SCORES     5

