#include "xparameters.h"
#include "xdevcfg.h"
#include "xil_cache.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"
#include "xil_types.h"

#include "raw/gesture_cnn_1d_network.h"
#include "raw/gesture_cnn_1d_normalization.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Partial configurations for network (RAW version)
#include "partial_bitstreams/rm1.h"

#if defined(XPAR_CNN_RAW_0_BASEADDR)
#define CNN_BASEADDR XPAR_CNN_RAW_0_BASEADDR
#elif defined(XPAR_HLS_NETWORK_0_BASEADDR)
#define CNN_BASEADDR XPAR_HLS_NETWORK_0_BASEADDR
#elif defined(XPAR_XHLS_NETWORK_0_BASEADDR)
#define CNN_BASEADDR XPAR_XHLS_NETWORK_0_BASEADDR
#elif defined(XPAR_XCNN_VITIS_0_BASEADDR)
#define CNN_BASEADDR XPAR_XCNN_VITIS_0_BASEADDR
#elif defined(XPAR_CNN_VITIS_0_BASEADDR)
#define CNN_BASEADDR XPAR_CNN_VITIS_0_BASEADDR
#else
#error "CNN base address not found; regenerate the Vitis platform from the Vivado XSA"
#endif

#define CNN_TIMEOUT_POLLS 100000000U
#define CNN_LOGIT_CANARY INT16_MIN
#define UART_LINE_CAPACITY 160U
#define CNN_CONTROL_BASEADDR CNN_BASEADDR
#define CNN_CONTROL_R_BASEADDR (CNN_BASEADDR + 0x10000U)
#define CNN_AP_CTRL_OFFSET 0x00U
#define CNN_AP_RETURN_OFFSET 0x10U
#define CNN_INPUT_OFFSET 0x10U
#define CNN_LOGITS_OFFSET 0x1cU
#define PCAP_LAST_TRANSFER 1U
#define DFX_GPIO_DATA_OFFSET 0x00U
#define DFX_GPIO_TRI_OFFSET 0x04U
#define DFX_DECOUPLE_MASK 0x1U
#define DFX_RESET_RELEASED_MASK 0x2U
#define DFX_ISOLATED_STATE DFX_DECOUPLE_MASK
#define DFX_RESET_RELEASED_STATE \
    (DFX_DECOUPLE_MASK | DFX_RESET_RELEASED_MASK)
#define DFX_RUNNING_STATE DFX_RESET_RELEASED_MASK

#if !defined(CNN_INPUT_SAMPLES) || !defined(CNN_INPUT_CHANNELS) || !defined(CNN_CLASS_COUNT)
#error "CNN network dimensions not properly defined"
#endif

_Static_assert(sizeof(rm1_bin) % sizeof(u32) == 0,
               "partial bitstream must contain complete 32-bit words");

static int16_t cnn_input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS]
    __attribute__((aligned(64)));
static int16_t cnn_logits[CNN_CLASS_COUNT] __attribute__((aligned(64)));
static XDcfg devcfg;
static int cnn_configured;

static int read_line(char *buffer, size_t capacity)
{
    size_t length = 0;
    int overflow = 0;

    for (;;) {
        const char character = (char)inbyte();
        if (character == '\r' || character == '\n') {
            break;
        }
        if (length + 1U < capacity && !overflow) {
            buffer[length++] = character;
        } else {
            overflow = 1;
        }
    }

    if (overflow) {
        return -1;
    }
    buffer[length] = '\0';
    return 1;
}

static int parse_upload_header(const char *line)
{
    static const char command[] = "infer-upload";
    const char *cursor = line + sizeof(command) - 1U;
    char *end = NULL;
    unsigned long sample_count;

    if (strncmp(line, command, sizeof(command) - 1U) != 0 ||
        !isspace((unsigned char)*cursor)) {
        return 0;
    }
    while (isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    if (!isdigit((unsigned char)*cursor)) {
        return 0;
    }

    errno = 0;
    sample_count = strtoul(cursor, &end, 10);
    if (errno == ERANGE || end == cursor) {
        return 0;
    }
    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return 0;
    }
    return sample_count == CNN_INPUT_SAMPLES ? 1 : -1;
}

static int parse_sample_line(const char *line, float sample[CNN_INPUT_CHANNELS])
{
    const char *cursor = line;

    for (int channel = 0; channel < CNN_INPUT_CHANNELS; ++channel) {
        char *end = NULL;

        while (isspace((unsigned char)*cursor)) {
            ++cursor;
        }
        errno = 0;
        sample[channel] = strtof(cursor, &end);
        if (end == cursor || errno == ERANGE || !isfinite(sample[channel])) {
            return 0;
        }
        if (channel + 1 < CNN_INPUT_CHANNELS) {
            if (!isspace((unsigned char)*end)) {
                return 0;
            }
            cursor = end;
        } else {
            cursor = end;
        }
    }

    while (isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    return *cursor == '\0';
}

static int16_t normalize_sample(float raw, int channel)
{
    const float normalized =
        (raw - cnn_normalization_mean[channel]) /
        cnn_normalization_std[channel];
    const float scaled = normalized * 256.0f;
    int32_t fixed_value;

    if (scaled >= (float)INT16_MAX) {
        return INT16_MAX;
    }
    if (scaled <= (float)INT16_MIN) {
        return INT16_MIN;
    }
    fixed_value = (int32_t)(scaled + (scaled >= 0.0f ? 0.5f : -0.5f));
    return (int16_t)fixed_value;
}

static void discard_samples(u32 count)
{
    char line[UART_LINE_CAPACITY];
    while (count-- > 0U) {
        (void)read_line(line, sizeof(line));
    }
}

static void cnn_write_u64(UINTPTR address, u64 value)
{
    Xil_Out32(address, (u32)value);
    Xil_Out32(address + 4U, (u32)(value >> 32));
}

static u64 cnn_read_u64(UINTPTR address)
{
    return (u64)Xil_In32(address) |
           ((u64)Xil_In32(address + 4U) << 32);
}

static int configure_cnn_region(void)
{
    XDcfg_Config *config;
    u32 timeout;
    u32 interrupt_status;

    if (cnn_configured) {
        return XST_SUCCESS;
    }

    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_TRI_OFFSET, 0x0U);
    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET,
              DFX_ISOLATED_STATE);

    xil_printf("Loading CNN partial bitstream\r\n");
    config = XDcfg_LookupConfig(XPAR_XDEVCFG_0_BASEADDR);
    if (config == NULL ||
        XDcfg_CfgInitialize(&devcfg, config, config->BaseAddr) != XST_SUCCESS) {
        return XST_FAILURE;
    }

    XDcfg_SelectPcapInterface(&devcfg);
    XDcfg_EnablePCAP(&devcfg);
    XDcfg_IntrClear(&devcfg, XDCFG_IXR_ALL_MASK);

    if (XDcfg_Transfer(
            &devcfg,
            (void *)((UINTPTR)rm1_bin | PCAP_LAST_TRANSFER),
            rm1_bin_len / sizeof(u32),
            (void *)(XDCFG_DMA_INVALID_ADDRESS | PCAP_LAST_TRANSFER),
            0U,
            XDCFG_NON_SECURE_PCAP_WRITE) != XST_SUCCESS) {
        return XST_FAILURE;
    }

    for (timeout = 0; timeout < CNN_TIMEOUT_POLLS; ++timeout) {
        interrupt_status = XDcfg_IntrGetStatus(&devcfg);
        if (interrupt_status & XDCFG_IXR_ERROR_FLAGS_MASK) {
            return XST_FAILURE;
        }
        if (interrupt_status & XDCFG_IXR_D_P_DONE_MASK) {
            Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET,
                      DFX_RESET_RELEASED_STATE);
            for (volatile u32 settle = 0; settle < 10000U; ++settle) {
            }
            Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET,
                      DFX_RUNNING_STATE);
            cnn_configured = 1;
            return XST_SUCCESS;
        }
    }

    return XST_FAILURE;
}

static int run_inference(void)
{
    u32 timeout;
    int predicted_from_logits = 0;
    int returned_prediction;
    const u64 input_address = (u64)(UINTPTR)cnn_input;
    const u64 logits_address = (u64)(UINTPTR)cnn_logits;

    if (configure_cnn_region() != XST_SUCCESS) {
        return XST_FAILURE;
    }

    for (int i = 0; i < CNN_CLASS_COUNT; ++i) {
        cnn_logits[i] = CNN_LOGIT_CANARY;
    }

    cnn_write_u64(CNN_CONTROL_R_BASEADDR + CNN_INPUT_OFFSET, input_address);
    cnn_write_u64(CNN_CONTROL_R_BASEADDR + CNN_LOGITS_OFFSET, logits_address);
    if (cnn_read_u64(CNN_CONTROL_R_BASEADDR + CNN_INPUT_OFFSET) !=
            input_address ||
        cnn_read_u64(CNN_CONTROL_R_BASEADDR + CNN_LOGITS_OFFSET) !=
            logits_address) {
        return XST_FAILURE;
    }

    const u32 control = Xil_In32(CNN_CONTROL_BASEADDR + CNN_AP_CTRL_OFFSET);
    Xil_Out32(CNN_CONTROL_BASEADDR + CNN_AP_CTRL_OFFSET,
              (control & 0x80U) | 0x01U);
    for (timeout = 0; timeout < CNN_TIMEOUT_POLLS; ++timeout) {
        if (Xil_In32(CNN_CONTROL_BASEADDR + CNN_AP_CTRL_OFFSET) & 0x02U) {
            break;
        }
    }
    if (timeout == CNN_TIMEOUT_POLLS) {
        return XST_FAILURE;
    }

    returned_prediction =
        (int)Xil_In32(CNN_CONTROL_BASEADDR + CNN_AP_RETURN_OFFSET);
    for (int class_index = 0; class_index < CNN_CLASS_COUNT; ++class_index) {
        if (cnn_logits[class_index] == CNN_LOGIT_CANARY) {
            return XST_FAILURE;
        }
        if (cnn_logits[class_index] > cnn_logits[predicted_from_logits]) {
            predicted_from_logits = class_index;
        }
    }
    if (returned_prediction < 0 ||
        returned_prediction >= CNN_CLASS_COUNT ||
        returned_prediction != predicted_from_logits) {
        return XST_FAILURE;
    }

    xil_printf("RESULT %d %s", returned_prediction,
               cnn_gesture_names[returned_prediction]);
    for (int class_index = 0; class_index < CNN_CLASS_COUNT; ++class_index) {
        xil_printf(" %d", (int)cnn_logits[class_index]);
    }
    xil_printf("\r\n");
    return XST_SUCCESS;
}

int main(void)
{
    Xil_DCacheDisable();
    xil_printf("UART ready; send ping or infer-upload %d\r\n",
               CNN_INPUT_SAMPLES);

    for (;;) {
        char line[UART_LINE_CAPACITY];
        int line_status = read_line(line, sizeof(line));
        if (line_status < 0) {
            xil_printf("ERROR command line too long\r\n");
            continue;
        }
        if (line[0] == '\0') {
            continue;
        }
        if (strcmp(line, "ping") == 0) {
            xil_printf("pong!\r\n");
            continue;
        }

        const int header_status = parse_upload_header(line);
        if (header_status == 0) {
            xil_printf("ERROR expected infer-upload <sample-count>\r\n");
            continue;
        }
        if (header_status < 0) {
            xil_printf("ERROR sample-count must be %d\r\n", CNN_INPUT_SAMPLES);
            continue;
        }

        xil_printf("READY %d %d\r\n", CNN_INPUT_SAMPLES, CNN_INPUT_CHANNELS);
        u32 sample_index = 0;
        for (sample_index = 0;
             sample_index < CNN_INPUT_SAMPLES;
             ++sample_index) {
            float sample[CNN_INPUT_CHANNELS];
            line_status = read_line(line, sizeof(line));
            if (line_status < 0 ||
                !parse_sample_line(line, sample)) {
                discard_samples(CNN_INPUT_SAMPLES - sample_index - 1U);
                xil_printf("ERROR invalid sample at index %d; expected %d finite values\r\n",
                           (int)sample_index, CNN_INPUT_CHANNELS);
                break;
            }
            for (int channel = 0; channel < CNN_INPUT_CHANNELS; ++channel) {
                cnn_input[sample_index * CNN_INPUT_CHANNELS + channel] =
                    normalize_sample(sample[channel], channel);
            }
        }
        if (sample_index != CNN_INPUT_SAMPLES) {
            continue;
        }

        xil_printf("OK upload-complete\r\n");
        if (run_inference() != XST_SUCCESS) {
            xil_printf("ERROR CNN inference failed or returned invalid output\r\n");
        }
    }
}
