// Board program for the SNN accelerator (PYNQ-Z2, Vitis 2026 SDT flow).
//
// 1) Self-test at start: all test windows from snn_imu_testdata.h are sent through the
//    FPGA IP and compared with the Python integer model (output as text).
// 2) Then UART replay mode (like the Lecture 8 lab): the PC script uart_test.py sends
//    spike windows, the board runs the SNN and sends back prediction, time and scores.
//
//    PC -> board : 0xAA 0x55 + T x uint16 spike words (little-endian)
//    board -> PC : 0xA5 + pred (uint8) + time_us (uint32) + 5 x int64 scores + 0x5A
//
// The spike words are written into the AXI BRAM, which the IP reads over m_axi.
// Files in the application's src folder: this file + snn_imu_testdata.h + snn_imu_preproc.h
// (both from train_SNN/hls_export/<variant>/, the variant must match the IP in the bitstream)
// UART: 115200 baud

#include <stdio.h>
#include "xparameters.h"
#include "xil_printf.h"
#include "xil_io.h"
// ---------------------------------------------------------------------------
// SNN IP registers, accessed directly (no generated driver needed, so the
// code works for every IP name: snn_imu, SNN_RAW, SNN_FIR, SNN_IIR).
// Offsets from the HLS synthesis report (s_axi_control):
// ---------------------------------------------------------------------------
#include "xil_types.h"
#include "xstatus.h"
#define SNN_CTRL      0x00U   // bit 0 ap_start, bit 1 ap_done, bit 2 ap_idle
#define SNN_SPIKES_LO 0x10U   // address of the spike buffer, low 32 bit
#define SNN_SPIKES_HI 0x14U   // address of the spike buffer, high 32 bit
#define SNN_PRED      0x1CU   // predicted class (argmax)
#define SNN_SCORES    0x40U   // 5 x int64 scores, low word first

typedef struct { UINTPTR base; } XSnn;

static int XSnn_Initialize(XSnn *s, UINTPTR base) { s->base = base; return XST_SUCCESS; }
static void XSnn_Set_spikes(XSnn *s, u64 addr) {
    Xil_Out32(s->base + SNN_SPIKES_LO, (u32)addr);
    Xil_Out32(s->base + SNN_SPIKES_HI, (u32)(addr >> 32));
}
static void XSnn_Start(XSnn *s) {
    u32 ctrl = Xil_In32(s->base + SNN_CTRL) & 0x80U;       // keep auto_restart bit
    Xil_Out32(s->base + SNN_CTRL, ctrl | 0x01U);
}
static u32 XSnn_IsDone(XSnn *s) { return (Xil_In32(s->base + SNN_CTRL) >> 1) & 0x1U; }
static u32 XSnn_Get_pred_r(XSnn *s) { return Xil_In32(s->base + SNN_PRED); }
static void XSnn_Read_scores_Words(XSnn *s, int offset, u32 *data, int length) {
    for (int i = 0; i < length; i++)
        data[i] = Xil_In32(s->base + SNN_SCORES + 4U * (u32)(offset + i));
}

#include "snn_imu_testdata.h"    // from train_SNN/hls_export/<variant>/ (train_SNNs.ipynb)
#include "snn_imu_preproc.h"     // snn_gesture_names (same folder)

// ---------------------------------------------------------------------------
// Base address of the IP (the name in xparameters.h depends on the tool flow)
// ---------------------------------------------------------------------------
#if defined(XPAR_XSNN_IMU_0_BASEADDR)
#define SNN_BASEADDR XPAR_XSNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_IMU_0_BASEADDR)
#define SNN_BASEADDR XPAR_SNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_IIR_0_BASEADDR)
#define SNN_BASEADDR XPAR_SNN_IIR_0_BASEADDR
#elif defined(XPAR_SNN_FIR_0_BASEADDR)
#define SNN_BASEADDR XPAR_SNN_FIR_0_BASEADDR
#elif defined(XPAR_SNN_RAW_0_BASEADDR)
#define SNN_BASEADDR XPAR_SNN_RAW_0_BASEADDR
#else
#define SNN_BASEADDR 0x43C00000U   // from the Vivado Address Editor (s_axi_control)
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
#define T_STEPS (sizeof(SNN_TEST_SPIKES[0]) / sizeof(SNN_TEST_SPIKES[0][0]))   // 208 in the current export
#define N_CLASS 5

// Spike buffer in the AXI BRAM (see Vivado Address Editor: axi_bram_ctrl_0 at 0x4000_0000, 8K).
// Both the PS and the IP's m_axi port reach it through the AXI SmartConnect.
// This region is not cached, so no cache flush is needed.
#define SPIKE_BUF_ADDR 0x40000000U
static volatile u32 *const spike_buf = (volatile u32 *)SPIKE_BUF_ADDR;

// ---------------------------------------------------------------------------
// UART: read and write single bytes (functions of the standalone BSP)
// ---------------------------------------------------------------------------
char inbyte(void);
void outbyte(char c);

static void send_bytes(const void *data, int n) {
    const u8 *p = (const u8 *)data;
    for (int i = 0; i < n; i++) outbyte((char)p[i]);
}

// ---------------------------------------------------------------------------
// Run the SNN on the window that is already in the BRAM
// ---------------------------------------------------------------------------
static int run_snn(XSnn *snn, long long scores[N_CLASS], ticks_t *ticks) {
    ticks_t t0 = timer_now();
    XSnn_Start(snn);
    while (!XSnn_IsDone(snn)) { }
    *ticks = timer_now() - t0;

    u32 words[2 * N_CLASS];
    XSnn_Read_scores_Words(snn, 0, words, 2 * N_CLASS);
    for (int c = 0; c < N_CLASS; c++)
        scores[c] = (long long)(((u64)words[2 * c + 1] << 32) | words[2 * c]);
    return (int)XSnn_Get_pred_r(snn);
}

// ---------------------------------------------------------------------------
// 1) Self-test with the test windows in snn_imu_testdata.h
// ---------------------------------------------------------------------------
static void self_test(XSnn *snn) {
    int correct = 0, pred_mismatch = 0, score_mismatch = 0;
    int cm[N_CLASS][N_CLASS] = {{0}};
    ticks_t t_total = 0;

    for (int n = 0; n < SNN_N_TEST; n++) {
        // copy one window into the BRAM: two 16-bit spike words per 32-bit write
        // 8-bit test spikes are widened to the IP's 16-bit spike words (two per 32-bit write)
        for (unsigned t = 0; t < T_STEPS; t += 2) {
            u32 lo = SNN_TEST_SPIKES[n][t];
            u32 hi = (t + 1 < T_STEPS) ? SNN_TEST_SPIKES[n][t + 1] : 0;
            spike_buf[t / 2] = lo | (hi << 16);
        }

        long long scores[N_CLASS];
        ticks_t ticks;
        int pred = run_snn(snn, scores, &ticks);
        t_total += ticks;

        // compare with the label and with the Python integer model
        if (pred == SNN_TEST_LABELS[n]) correct++;
        if (pred >= 0 && pred < N_CLASS) cm[SNN_TEST_LABELS[n]][pred]++;
        if (pred != SNN_EXPECTED_PRED[n]) pred_mismatch++;
        for (int c = 0; c < N_CLASS; c++)
            if (scores[c] != SNN_EXPECTED_SCORE[n][c]) { score_mismatch++; break; }
    }

    u32 us_total = (u32)((t_total * 1000000ULL) / timer_ticks_per_second());
    xil_printf("Test windows        : %d (T = %d)\r\n", SNN_N_TEST, (int)T_STEPS);
    xil_printf("Accuracy            : %d / %d\r\n", correct, SNN_N_TEST);
    xil_printf("Pred. vs Python int : %d mismatches\r\n", pred_mismatch);
    xil_printf("Score vs Python int : %d windows differ\r\n", score_mismatch);
    xil_printf("Inference time      : %u us total, %u us per window\r\n", us_total, us_total / SNN_N_TEST);

    xil_printf("\r\nConfusion matrix (rows = true, cols = predicted)\r\n");
    for (int r = 0; r < N_CLASS; r++) {
        xil_printf("%s\t", snn_gesture_names[r]);
        for (int c = 0; c < N_CLASS; c++) xil_printf("%5d", cm[r][c]);
        xil_printf("\r\n");
    }
    if (pred_mismatch == 0 && score_mismatch == 0)
        xil_printf("\r\nPASS: FPGA is bit-exact with the Python integer model.\r\n");
    else
        xil_printf("\r\nFAIL: FPGA differs from the Python integer model.\r\n");
}

// ---------------------------------------------------------------------------
// 2) UART replay: receive a window from the PC, run the SNN, send the result
// ---------------------------------------------------------------------------
static void uart_replay(XSnn *snn) {
    xil_printf("\r\nREADY: waiting for spike windows from uart_test.py (%d words each)\r\n", (int)T_STEPS);

    while (1) {
        // wait for the header 0xAA 0x55 (other bytes are ignored)
        if ((u8)inbyte() != 0xAA) continue;
        if ((u8)inbyte() != 0x55) continue;

        // receive T spike words (low byte first) and write them into the BRAM
        for (unsigned t = 0; t < T_STEPS; t += 2) {
            u32 lo0 = (u8)inbyte(), hi0 = (u8)inbyte();          // word t
            u32 lo1 = (u8)inbyte(), hi1 = (u8)inbyte();          // word t + 1
            spike_buf[t / 2] = (lo0 | (hi0 << 8)) | ((lo1 | (hi1 << 8)) << 16);
        }

        long long scores[N_CLASS];
        ticks_t ticks;
        u8 pred = (u8)run_snn(snn, scores, &ticks);
        u32 time_us = (u32)((ticks * 1000000ULL) / timer_ticks_per_second());

        // answer: 0xA5, pred, time, scores, 0x5A (ARM is little-endian, like the PC)
        outbyte((char)0xA5);
        send_bytes(&pred, 1);
        send_bytes(&time_us, 4);
        send_bytes(scores, 8 * N_CLASS);
        outbyte((char)0x5A);
    }
}

// ---------------------------------------------------------------------------
int main(void) {
    XSnn snn;

    xil_printf("\r\n===== SNN IMU board test =====\r\n");
    timer_start();

    if (XSnn_Initialize(&snn, SNN_BASEADDR) != XST_SUCCESS) {
        xil_printf("ERROR: SNN driver Initialize failed\r\n");
        return -1;
    }
    XSnn_Set_spikes(&snn, (u64)SPIKE_BUF_ADDR);              // where the IP reads the spikes

    self_test(&snn);        // 1) built-in test windows
    uart_replay(&snn);      // 2) windows from the PC (never returns)
    return 0;
}
