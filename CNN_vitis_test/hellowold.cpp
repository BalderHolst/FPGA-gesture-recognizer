#include "xparameters.h"
#include "xdevcfg.h"
#include "xil_cache.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"
#include "xil_types.h"

namespace raw {
    #include "raw/gesture_cnn_1d_network.h"
    #include "raw/gesture_cnn_1d_normalization.h"
    constexpr int input_samples = CNN_INPUT_SAMPLES;
    constexpr int input_channels = CNN_INPUT_CHANNELS;
    constexpr int class_count = CNN_CLASS_COUNT;
#undef CNN_INPUT_SAMPLES
#undef CNN_INPUT_CHANNELS
#undef CNN_CLASS_COUNT
#undef CNN_POOL1_SIZE
#undef CNN_POOL2_SIZE
}

namespace fir {
    #include "fir/gesture_cnn_1d_network.h"
    #include "fir/gesture_cnn_1d_normalization.h"
    constexpr int input_samples = CNN_INPUT_SAMPLES;
    constexpr int input_channels = CNN_INPUT_CHANNELS;
    constexpr int class_count = CNN_CLASS_COUNT;
#undef CNN_INPUT_SAMPLES
#undef CNN_INPUT_CHANNELS
#undef CNN_CLASS_COUNT
#undef CNN_POOL1_SIZE
#undef CNN_POOL2_SIZE
}

namespace iir {
    #include "iir/gesture_cnn_1d_network.h"
    #include "iir/gesture_cnn_1d_normalization.h"
    constexpr int input_samples = CNN_INPUT_SAMPLES;
    constexpr int input_channels = CNN_INPUT_CHANNELS;
    constexpr int class_count = CNN_CLASS_COUNT;
#undef CNN_INPUT_SAMPLES
#undef CNN_INPUT_CHANNELS
#undef CNN_CLASS_COUNT
#undef CNN_POOL1_SIZE
#undef CNN_POOL2_SIZE
}

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Partial configurations for the three CNN variants.
#include "partial_bitstreams/rm1.h"
#include "partial_bitstreams/rm2.h"
#include "partial_bitstreams/rm3.h"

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

static_assert(raw::input_samples == fir::input_samples &&
              raw::input_samples == iir::input_samples,
              "network sample counts differ");
static_assert(raw::input_channels == fir::input_channels &&
              raw::input_channels == iir::input_channels,
              "network channel counts differ");
static_assert(raw::class_count == fir::class_count &&
              raw::class_count == iir::class_count,
              "network class counts differ");

static_assert(sizeof(rm1_bin) % sizeof(u32) == 0,
              "partial bitstream must contain complete 32-bit words");
static_assert(sizeof(rm2_bin) % sizeof(u32) == 0,
              "partial bitstream must contain complete 32-bit words");
static_assert(sizeof(rm3_bin) % sizeof(u32) == 0,
              "partial bitstream must contain complete 32-bit words");

static int16_t cnn_input[raw::input_samples * raw::input_channels]
    __attribute__((aligned(64)));
static int16_t cnn_logits[raw::class_count] __attribute__((aligned(64)));
static XDcfg devcfg;

enum class Network {
    raw,
    fir,
    iir,
    none
};

static Network active_network = Network::raw;
static Network loaded_network = Network::none;

static bool command_equals(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        if (tolower(static_cast<unsigned char>(*left)) !=
            tolower(static_cast<unsigned char>(*right))) {
            return false;
        }
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

static Network parse_network_command(const char *line)
{
    if (command_equals(line, "CNN RAW")) {
        return Network::raw;
    }
    if (command_equals(line, "CNN FIR")) {
        return Network::fir;
    }
    if (command_equals(line, "CNN IIR")) {
        return Network::iir;
    }
    return Network::none;
}

static const char *network_name(Network network)
{
    switch (network) {
        case Network::raw:
            return "RAW";
        case Network::fir:
            return "FIR";
        case Network::iir:
            return "IIR";
        case Network::none:
            return "NONE";
    }
    return "NONE";
}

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
    return sample_count == raw::input_samples ? 1 : -1;
}

static int parse_sample_line(const char *line, float sample[raw::input_channels])
{
    const char *cursor = line;

    for (int channel = 0; channel < raw::input_channels; ++channel) {
        char *end = NULL;

        while (isspace((unsigned char)*cursor)) {
            ++cursor;
        }
        errno = 0;
        sample[channel] = strtof(cursor, &end);
        if (end == cursor || errno == ERANGE || !isfinite(sample[channel])) {
            return 0;
        }
        if (channel + 1 < raw::input_channels) {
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

static int16_t normalize_sample(float raw_value, int channel)
{
    float mean;
    float standard_deviation;
    switch (active_network) {
        case Network::raw:
            mean = raw::cnn_normalization_mean[channel];
            standard_deviation = raw::cnn_normalization_std[channel];
            break;
        case Network::fir:
            mean = fir::cnn_normalization_mean[channel];
            standard_deviation = fir::cnn_normalization_std[channel];
            break;
        case Network::iir:
            mean = iir::cnn_normalization_mean[channel];
            standard_deviation = iir::cnn_normalization_std[channel];
            break;
        case Network::none:
            return INT16_MIN;
    }
    const float normalized = (raw_value - mean) / standard_deviation;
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

static int configure_cnn_region(Network network)
{
    XDcfg_Config *config;
    u32 timeout;
    u32 interrupt_status;
    const unsigned char *bitstream;
    unsigned int bitstream_length;

    if (loaded_network == network) {
        return XST_SUCCESS;
    }

    switch (network) {
        case Network::raw:
            bitstream = rm1_bin;
            bitstream_length = rm1_bin_len;
            break;
        case Network::fir:
            bitstream = rm2_bin;
            bitstream_length = rm2_bin_len;
            break;
        case Network::iir:
            bitstream = rm3_bin;
            bitstream_length = rm3_bin_len;
            break;
        case Network::none:
            return XST_FAILURE;
    }

    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_TRI_OFFSET, 0x0U);
    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET,
              DFX_ISOLATED_STATE);

    xil_printf("Loading CNN %s partial bitstream\r\n",
               network_name(network));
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
            (void *)((UINTPTR)bitstream | PCAP_LAST_TRANSFER),
            bitstream_length / sizeof(u32),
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
            loaded_network = network;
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

    if (configure_cnn_region(active_network) != XST_SUCCESS) {
        return XST_FAILURE;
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
    for (int class_index = 0; class_index < raw::class_count; ++class_index) {
        if (cnn_logits[class_index] > cnn_logits[predicted_from_logits]) {
            predicted_from_logits = class_index;
        }
    }
    if (returned_prediction < 0 ||
        returned_prediction >= raw::class_count ||
        returned_prediction != predicted_from_logits) {
        return XST_FAILURE;
    }

    const char *gesture_name;
    switch (active_network) {
        case Network::raw:
            gesture_name = raw::cnn_gesture_names[returned_prediction];
            break;
        case Network::fir:
            gesture_name = fir::cnn_gesture_names[returned_prediction];
            break;
        case Network::iir:
            gesture_name = iir::cnn_gesture_names[returned_prediction];
            break;
        case Network::none:
            return XST_FAILURE;
    }
    xil_printf("RESULT %d %s", returned_prediction, gesture_name);
    for (int class_index = 0; class_index < raw::class_count; ++class_index) {
        xil_printf(" %d", (int)cnn_logits[class_index]);
    }
    xil_printf("\r\n");
    return XST_SUCCESS;
}

int main(void)
{
    Xil_DCacheDisable();
    xil_printf("UART ready; send ping or infer-upload %d\r\n",
               raw::input_samples);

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
        if (command_equals(line, "ping")) {
            xil_printf("pong!\r\n");
            continue;
        }

        const Network requested_network = parse_network_command(line);
        if (requested_network != Network::none) {
            if (configure_cnn_region(requested_network) != XST_SUCCESS) {
                xil_printf("ERROR failed to load CNN %s\r\n",
                           network_name(requested_network));
                continue;
            }
            active_network = requested_network;
            xil_printf("OK CNN %s\r\n", network_name(active_network));
            continue;
        }

        const int header_status = parse_upload_header(line);
        if (header_status == 0) {
            xil_printf("ERROR expected infer-upload <sample-count>\r\n");
            continue;
        }
        if (header_status < 0) {
            xil_printf("ERROR sample-count must be %d\r\n", raw::input_samples);
            continue;
        }

        xil_printf("READY %d %d\r\n",
                   raw::input_samples, raw::input_channels);
        u32 sample_index = 0;
        for (sample_index = 0;
             sample_index < raw::input_samples;
             ++sample_index) {
            float sample[raw::input_channels];
            line_status = read_line(line, sizeof(line));
            if (line_status < 0 ||
                !parse_sample_line(line, sample)) {
                discard_samples(raw::input_samples - sample_index - 1U);
                xil_printf("ERROR invalid sample at index %d; expected %d finite values\r\n",
                           (int)sample_index, raw::input_channels);
                break;
            }
            for (int channel = 0; channel < raw::input_channels; ++channel) {
                cnn_input[sample_index * raw::input_channels + channel] =
                    normalize_sample(sample[channel], channel);
            }
        }
        if (sample_index != raw::input_samples) {
            continue;
        }

        xil_printf("OK upload-complete\r\n");
        if (run_inference() != XST_SUCCESS) {
            xil_printf("ERROR CNN inference failed or returned invalid output\r\n");
        }
    }
}
