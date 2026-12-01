// Board test for the SNN accelerator (PYNQ-Z2).
// Sends all test windows from snn_imu_testdata.h through the FPGA IP and compares
// the prediction and scores with the Python integer model. No sensor, no PC script needed.
//
// Files in the application's src folder: this file + snn_imu_testdata.h
// UART: 115200 baud

#include <stdio.h>
#include "xparameters.h"
#include "xil_printf.h"
#include "xil_io.h"
#include "sleep.h"              // sleep() to repeat the test every few seconds
#include "xsnn_imu.h"            // driver generated from the HLS IP
#include "snn_imu_testdata.h"    // from export_fpga.py
 
// ---------------------------------------------------------------------------
// Base address of the IP (the name in xparameters.h depends on the tool flow)
// ---------------------------------------------------------------------------
#if defined(XPAR_XSNN_IMU_0_BASEADDR)
#define SNN_BASEADDR XPAR_XSNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_IMU_0_BASEADDR)
#define SNN_BASEADDR XPAR_SNN_IMU_0_BASEADDR
#else
#error "Base address not found: open xparameters.h, search for SNN_IMU and set SNN_BASEADDR by hand"
#endif
 
// ---------------------------------------------------------------------------
// Cortex-A9 global timer, read directly (xtime_l.h does not exist in the SDT flow)
// ---------------------------------------------------------------------------
#define GTIMER_BASE   0xF8F00200U
#define GTIMER_LOW    (GTIMER_BASE + 0x00U)
#define GTIMER_HIGH   (GTIMER_BASE + 0x04U)
#define GTIMER_CTRL   (GTIMER_BASE + 0x08U)
 
// CPU clock of the PS. Check it in Vivado: Zynq block -> Clock Configuration -> CPU.
#if defined(XPAR_CPU_CORE_CLOCK_FREQ_HZ)
#define CPU_HZ ((unsigned long long)XPAR_CPU_CORE_CLOCK_FREQ_HZ)
#else
#define CPU_HZ 650000000ULL
#endif
 
typedef unsigned long long ticks_t;
 
static void timer_start(void) {
    u32 ctrl = Xil_In32(GTIMER_CTRL);
    if (!(ctrl & 1U)) Xil_Out32(GTIMER_CTRL, ctrl | 1U);        // make sure the timer runs
}
 
static ticks_t timer_ticks_per_second(void) {
    u32 prescaler = (Xil_In32(GTIMER_CTRL) >> 8) & 0xFFU;
    return CPU_HZ / 2ULL / (prescaler + 1ULL);                   // CPU/2 / (prescaler + 1)
}
 
static ticks_t timer_now(void) {
    u32 hi, lo;
    do {                                                          // high, low, high again
        hi = Xil_In32(GTIMER_HIGH);
        lo = Xil_In32(GTIMER_LOW);
    } while (hi != Xil_In32(GTIMER_HIGH));
    return ((ticks_t)hi << 32) | lo;
}
 
// ---------------------------------------------------------------------------
#define T_STEPS (sizeof(TEST_SPIKES[0]) / sizeof(TEST_SPIKES[0][0]))
#define N_CLASS 5
 
// Spike buffer in the AXI BRAM (see Vivado Address Editor: axi_bram_ctrl_0 at 0x4000_0000, 8K).
// Both the PS and the IP's m_axi port reach it through the AXI SmartConnect.
// This region is not cached, so no cache flush is needed.
#define SPIKE_BUF_ADDR 0x40000000U
static volatile u32 *const spike_buf = (volatile u32 *)SPIKE_BUF_ADDR;
 
int main(void) {
    XSnn_imu snn;
    int correct = 0, pred_mismatch = 0, score_mismatch = 0;
    int cm[N_CLASS][N_CLASS] = {{0}};
    ticks_t t_total = 0;
 
    xil_printf("\r\n===== SNN IMU board test =====\r\n");
    timer_start();
 
    if (XSnn_imu_Initialize(&snn, SNN_BASEADDR) != XST_SUCCESS) {
        xil_printf("ERROR: XSnn_imu_Initialize failed\r\n");
        return -1;
    }
    XSnn_imu_Set_spikes(&snn, (u64)SPIKE_BUF_ADDR);              // where the IP reads the spikes
 
    // repeat the whole test every 3 s, so the output is not missed when the
    // serial monitor is opened after the program has started
    while (1) {
    correct = 0; pred_mismatch = 0; score_mismatch = 0; t_total = 0;
    for (int r = 0; r < N_CLASS; r++)
        for (int c = 0; c < N_CLASS; c++) cm[r][c] = 0;
 
    for (int n = 0; n < N_TEST; n++) {
        // 1) copy one window into the BRAM: two 16-bit spike words per 32-bit write
        for (unsigned t = 0; t < T_STEPS; t += 2)
            spike_buf[t / 2] = (u32)TEST_SPIKES[n][t] | ((u32)TEST_SPIKES[n][t + 1] << 16);
 
        // 2) run the accelerator and wait until it is done
        ticks_t t0 = timer_now();
        XSnn_imu_Start(&snn);
        while (!XSnn_imu_IsDone(&snn)) { }
        ticks_t t1 = timer_now();
        t_total += (t1 - t0);
 
        // 3) read the result
        int pred = (int)XSnn_imu_Get_pred_r(&snn);
        u32 words[2 * N_CLASS];
        XSnn_imu_Read_scores_Words(&snn, 0, (word_type *)words, 2 * N_CLASS);
 
        // 4) compare with the label and with the Python integer model
        if (pred == TEST_LABELS[n]) correct++;
        if (pred >= 0 && pred < N_CLASS) cm[TEST_LABELS[n]][pred]++;
        if (pred != EXPECTED_PRED[n]) pred_mismatch++;
        for (int c = 0; c < N_CLASS; c++) {
            long long s = (long long)(((u64)words[2 * c + 1] << 32) | words[2 * c]);
            if (s != EXPECTED_SCORE[n][c]) { score_mismatch++; break; }
        }
    }
 
    u32 us_total = (u32)((t_total * 1000000ULL) / timer_ticks_per_second());
    xil_printf("Test windows        : %d\r\n", N_TEST);
    xil_printf("Accuracy            : %d / %d\r\n", correct, N_TEST);
    xil_printf("Pred. vs Python int : %d mismatches\r\n", pred_mismatch);
    xil_printf("Score vs Python int : %d windows differ\r\n", score_mismatch);
    xil_printf("Inference time      : %u us total, %u us per window\r\n", us_total, us_total / N_TEST);
 
    xil_printf("\r\nConfusion matrix (rows = true, cols = predicted)\r\n");
    for (int r = 0; r < N_CLASS; r++) {
        xil_printf("%s\t", SNN_CLASSES[r]);
        for (int c = 0; c < N_CLASS; c++) xil_printf("%5d", cm[r][c]);
        xil_printf("\r\n");
    }
 
    if (pred_mismatch == 0 && score_mismatch == 0)
        xil_printf("\r\nPASS: FPGA is bit-exact with the Python integer model.\r\n");
    else
        xil_printf("\r\nFAIL: FPGA differs from the Python integer model.\r\n");
 
    sleep(3);
    }   // while (1)
    return 0;
}