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

namespace snn_raw {
    #include "raw/snn_imu_preproc.h"
}
#undef SNN_IMU_PREPROC_H

namespace snn_fir {
    #include "fir/snn_imu_preproc.h"
}
#undef SNN_IMU_PREPROC_H

namespace snn_iir {
    #include "iir/snn_imu_preproc.h"
}
#undef SNN_IMU_PREPROC_H

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "partial_bitstreams/cnn_raw.h"
#include "partial_bitstreams/cnn_fir.h"
#include "partial_bitstreams/cnn_iir.h"
#include "partial_bitstreams/snn_raw.h"
#include "partial_bitstreams/snn_fir.h"
#include "partial_bitstreams/snn_iir.h"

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
#elif defined(XPAR_XSNN_IMU_0_BASEADDR)
#define CNN_BASEADDR XPAR_XSNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_IMU_0_BASEADDR)
#define CNN_BASEADDR XPAR_SNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_RAW_0_BASEADDR)
#define CNN_BASEADDR XPAR_SNN_RAW_0_BASEADDR
#else
#error "Reconfigurable network base address not found; regenerate the Vitis platform from the Vivado XSA"
#endif

#define CNN_TIMEOUT_POLLS 100000000U
#define UART_LINE_CAPACITY 160U
#define CNN_CONTROL_BASEADDR CNN_BASEADDR
#define CNN_CONTROL_R_BASEADDR (CNN_BASEADDR + 0x10000U)
#define CNN_AP_CTRL_OFFSET 0x00U
#define CNN_AP_RETURN_OFFSET 0x10U
#define CNN_INPUT_OFFSET 0x10U
#define CNN_LOGITS_OFFSET 0x1cU
#define SNN_SPIKES_OFFSET 0x10U
#define SNN_PREDICTION_OFFSET 0x1cU
#define SNN_SCORES_OFFSET 0x40U
#if defined(XPAR_AXI_BRAM_CTRL_0_BASEADDR)
#define SNN_SPIKE_BUFFER_CPU_ADDR XPAR_AXI_BRAM_CTRL_0_BASEADDR
#elif defined(XPAR_AXI_BRAM_CTRL_0_CTRL_BASEADDR)
#define SNN_SPIKE_BUFFER_CPU_ADDR XPAR_AXI_BRAM_CTRL_0_CTRL_BASEADDR
#else
#define SNN_SPIKE_BUFFER_CPU_ADDR 0x40020000U
#endif
#define SNN_SPIKE_BUFFER_IP_ADDR SNN_SPIKE_BUFFER_CPU_ADDR
#define SNN_INPUT_SAMPLES 208U
#define SNN_INPUT_CHANNELS 6U
#define SNN_CLASS_COUNT 5U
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

static_assert(sizeof(cnn_raw_bit) % sizeof(u32) == 0,
              "CNN RAW partial bitstream must contain complete 32-bit words");
static_assert(sizeof(cnn_fir_bit) % sizeof(u32) == 0,
              "CNN FIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(cnn_iir_bit) % sizeof(u32) == 0,
              "CNN IIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(snn_raw_bit) % sizeof(u32) == 0,
              "SNN RAW partial bitstream must contain complete 32-bit words");
static_assert(sizeof(snn_fir_bit) % sizeof(u32) == 0,
              "SNN FIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(snn_iir_bit) % sizeof(u32) == 0,
              "SNN IIR partial bitstream must contain complete 32-bit words");
static int16_t cnn_input[raw::input_samples * raw::input_channels]
    __attribute__((aligned(64)));
static int16_t cnn_logits[raw::class_count] __attribute__((aligned(64)));
static float snn_samples[SNN_INPUT_SAMPLES * SNN_INPUT_CHANNELS];
static XDcfg devcfg;

enum class Network {
    cnn_raw,
    cnn_fir,
    cnn_iir,
    snn_raw,
    snn_fir,
    snn_iir,
    none
};

static Network active_network = Network::cnn_raw;
static Network loaded_network = Network::none;

static const char *snn_gesture_names[SNN_CLASS_COUNT] = {
    "circle", "square", "triangle", "stroke", "idle"
};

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
        return Network::cnn_raw;
    }
    if (command_equals(line, "CNN FIR")) {
        return Network::cnn_fir;
    }
    if (command_equals(line, "CNN IIR")) {
        return Network::cnn_iir;
    }
    if (command_equals(line, "SNN RAW")) {
        return Network::snn_raw;
    }
    if (command_equals(line, "SNN FIR")) {
        return Network::snn_fir;
    }
    if (command_equals(line, "SNN IIR")) {
        return Network::snn_iir;
    }
    return Network::none;
}

static bool is_snn(Network network)
{
    return network == Network::snn_raw ||
           network == Network::snn_fir ||
           network == Network::snn_iir;
}

static const char *network_name(Network network)
{
    switch (network) {
        case Network::cnn_raw:
        case Network::snn_raw:
            return "RAW";
        case Network::cnn_fir:
        case Network::snn_fir:
            return "FIR";
        case Network::cnn_iir:
        case Network::snn_iir:
            return "IIR";
        case Network::none:
            return "NONE";
    }
    return "NONE";
}

static const char *network_type_name(Network network)
{
    return is_snn(network) ? "SNN" : "CNN";
}

static u32 network_input_samples(Network network)
{
    return is_snn(network) ? SNN_INPUT_SAMPLES : raw::input_samples;
}

static u32 network_input_channels(Network network)
{
    return is_snn(network) ? SNN_INPUT_CHANNELS : raw::input_channels;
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
    return sample_count == network_input_samples(active_network) ? 1 : -1;
}

static int parse_sample_line(const char *line, float *sample, int channels)
{
    const char *cursor = line;

    for (int channel = 0; channel < channels; ++channel) {
        char *end = NULL;

        while (isspace((unsigned char)*cursor)) {
            ++cursor;
        }
        errno = 0;
        sample[channel] = strtof(cursor, &end);
        if (end == cursor || errno == ERANGE || !isfinite(sample[channel])) {
            return 0;
        }
        if (channel + 1 < channels) {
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
        case Network::cnn_raw:
            mean = raw::cnn_normalization_mean[channel];
            standard_deviation = raw::cnn_normalization_std[channel];
            break;
        case Network::cnn_fir:
            mean = fir::cnn_normalization_mean[channel];
            standard_deviation = fir::cnn_normalization_std[channel];
            break;
        case Network::cnn_iir:
            mean = iir::cnn_normalization_mean[channel];
            standard_deviation = iir::cnn_normalization_std[channel];
            break;
        case Network::snn_raw:
        case Network::snn_fir:
        case Network::snn_iir:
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

static int configure_network_region(Network network)
{
    XDcfg_Config *config;
    u32 timeout;
    u32 interrupt_status;
    const unsigned char *bitstream;
    unsigned int bitstream_length;

    if (loaded_network == network) {
        return XST_SUCCESS;
    }
    loaded_network = Network::none;

    switch (network) {
        case Network::cnn_raw:
            bitstream = cnn_raw_bit;
            bitstream_length = cnn_raw_bit_len;
            break;
        case Network::cnn_fir:
            bitstream = cnn_fir_bit;
            bitstream_length = cnn_fir_bit_len;
            break;
        case Network::cnn_iir:
            bitstream = cnn_iir_bit;
            bitstream_length = cnn_iir_bit_len;
            break;
        case Network::snn_raw:
            bitstream = snn_raw_bit;
            bitstream_length = snn_raw_bit_len;
            break;
        case Network::snn_fir:
            bitstream = snn_fir_bit;
            bitstream_length = snn_fir_bit_len;
            break;
        case Network::snn_iir:
            bitstream = snn_iir_bit;
            bitstream_length = snn_iir_bit_len;
            break;
        case Network::none:
            return XST_FAILURE;
    }

    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_TRI_OFFSET, 0x0U);
    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET,
              DFX_ISOLATED_STATE);

    xil_printf("Loading %s %s partial bitstream\r\n",
               network_type_name(network), network_name(network));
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

    if (configure_network_region(active_network) != XST_SUCCESS) {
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
        case Network::cnn_raw:
            gesture_name = raw::cnn_gesture_names[returned_prediction];
            break;
        case Network::cnn_fir:
            gesture_name = fir::cnn_gesture_names[returned_prediction];
            break;
        case Network::cnn_iir:
            gesture_name = iir::cnn_gesture_names[returned_prediction];
            break;
        case Network::snn_raw:
        case Network::snn_fir:
        case Network::snn_iir:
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

static void filter_channel(
    const float *input,
    float *output,
    int sample_count,
    const float *numerator,
    int numerator_length,
    const float *denominator,
    int denominator_length)
{
    const int state_length =
        (numerator_length > denominator_length
             ? numerator_length
             : denominator_length) -
        1;
    float state[31];

    if (state_length <= 0) {
        for (int sample = 0; sample < sample_count; ++sample) {
            output[sample] = numerator[0] * input[sample];
        }
        return;
    }

    for (int index = state_length - 1; index >= 0; --index) {
        const float b = index + 1 < numerator_length
            ? numerator[index + 1]
            : 0.0f;
        const float a = index + 1 < denominator_length
            ? denominator[index + 1]
            : 0.0f;
        state[index] = b - a +
            (index + 1 < state_length ? state[index + 1] : 0.0f);
    }
    for (int index = 0; index < state_length; ++index) {
        state[index] *= input[0];
    }

    for (int sample = 0; sample < sample_count; ++sample) {
        output[sample] = numerator[0] * input[sample] + state[0];
        for (int index = 0; index < state_length; ++index) {
            const float b = index + 1 < numerator_length
                ? numerator[index + 1]
                : 0.0f;
            const float a = index + 1 < denominator_length
                ? denominator[index + 1]
                : 0.0f;
            state[index] = b * input[sample] - a * output[sample] +
                (index + 1 < state_length ? state[index + 1] : 0.0f);
        }
    }
}

static int prepare_snn_spikes(void)
{
    volatile u32 *spike_buffer =
        reinterpret_cast<volatile u32 *>(SNN_SPIKE_BUFFER_CPU_ADDR);
    float filtered[SNN_INPUT_SAMPLES];

    for (int channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        const float *mean;
        const float *standard_deviation;

        for (int sample = 0; sample < SNN_INPUT_SAMPLES; ++sample) {
            filtered[sample] =
                snn_samples[sample * SNN_INPUT_CHANNELS + channel];
        }

        switch (active_network) {
            case Network::snn_raw:
                mean = snn_raw::NORM_MEAN;
                standard_deviation = snn_raw::NORM_STD;
                break;
            case Network::snn_fir: {
                float channel_input[SNN_INPUT_SAMPLES];
                memcpy(channel_input, filtered, sizeof(channel_input));
                filter_channel(
                    channel_input, filtered, SNN_INPUT_SAMPLES,
                    snn_fir::FILT_B, 31,
                    snn_fir::FILT_A, 1);
                mean = snn_fir::NORM_MEAN;
                standard_deviation = snn_fir::NORM_STD;
                break;
            }
            case Network::snn_iir: {
                float channel_input[SNN_INPUT_SAMPLES];
                memcpy(channel_input, filtered, sizeof(channel_input));
                filter_channel(
                    channel_input, filtered, SNN_INPUT_SAMPLES,
                    snn_iir::FILT_B, 3,
                    snn_iir::FILT_A, 3);
                mean = snn_iir::NORM_MEAN;
                standard_deviation = snn_iir::NORM_STD;
                break;
            }
            case Network::cnn_raw:
            case Network::cnn_fir:
            case Network::cnn_iir:
            case Network::none:
                return XST_FAILURE;
        }

        for (int sample = 0; sample < SNN_INPUT_SAMPLES; ++sample) {
            snn_samples[sample * SNN_INPUT_CHANNELS + channel] =
                (filtered[sample] - mean[channel]) /
                standard_deviation[channel];
        }
    }

    float threshold;
    switch (active_network) {
        case Network::snn_raw:
            threshold = snn_raw::DELTA_THRESHOLD;
            break;
        case Network::snn_fir:
            threshold = snn_fir::DELTA_THRESHOLD;
            break;
        case Network::snn_iir:
            threshold = snn_iir::DELTA_THRESHOLD;
            break;
        case Network::cnn_raw:
        case Network::cnn_fir:
        case Network::cnn_iir:
        case Network::none:
            return XST_FAILURE;
    }
    float reference[SNN_INPUT_CHANNELS];
    for (int channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        reference[channel] = snn_samples[channel];
    }
    for (int sample = 0; sample < SNN_INPUT_SAMPLES; sample += 2) {
        u32 packed = 0;
        for (int word = 0;
             word < 2 && sample + word < SNN_INPUT_SAMPLES;
             ++word) {
            u16 spikes = 0;
            const int time_step = sample + word;
            for (int channel = 0;
                 channel < SNN_INPUT_CHANNELS;
                 ++channel) {
                const float delta =
                    snn_samples[
                        time_step * SNN_INPUT_CHANNELS + channel] -
                    reference[channel];
                if (delta >= threshold) {
                    spikes |= (u16)(1U << (2 * channel));
                    reference[channel] += threshold;
                }
                if (delta <= -threshold) {
                    spikes |= (u16)(1U << (2 * channel + 1));
                    reference[channel] -= threshold;
                }
            }
            packed |= (u32)spikes << (16 * word);
        }
        spike_buffer[sample / 2] = packed;
        if (spike_buffer[sample / 2] != packed) {
            return XST_FAILURE;
        }
    }
    return XST_SUCCESS;
}

static void print_snn_score(int64_t score)
{
    char text[22];
    int length = 0;
    u64 magnitude;

    if (score < 0) {
        magnitude = (u64)(-(score + 1)) + 1U;
    } else {
        magnitude = (u64)score;
    }
    do {
        text[length++] = (char)('0' + magnitude % 10U);
        magnitude /= 10U;
    } while (magnitude != 0U);
    if (score < 0) {
        text[length++] = '-';
    }
    for (int index = 0; index < length / 2; ++index) {
        const char temporary = text[index];
        text[index] = text[length - index - 1];
        text[length - index - 1] = temporary;
    }
    text[length] = '\0';
    xil_printf("%s", text);
}

static int run_snn_inference(void)
{
    int64_t scores[SNN_CLASS_COUNT];
    u32 timeout;

    if (configure_network_region(active_network) != XST_SUCCESS) {
        xil_printf("ERROR SNN region configuration failed\r\n");
        return XST_FAILURE;
    }
    if (prepare_snn_spikes() != XST_SUCCESS) {
        xil_printf("ERROR SNN BRAM preparation failed\r\n");
        return XST_FAILURE;
    }

    cnn_write_u64(
        CNN_CONTROL_BASEADDR + SNN_SPIKES_OFFSET,
        (u64)SNN_SPIKE_BUFFER_IP_ADDR);
    if (cnn_read_u64(CNN_CONTROL_BASEADDR + SNN_SPIKES_OFFSET) !=
        (u64)SNN_SPIKE_BUFFER_IP_ADDR) {
        xil_printf("ERROR SNN spike pointer readback failed\r\n");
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
        xil_printf("ERROR SNN accelerator timed out\r\n");
        return XST_FAILURE;
    }

    const int prediction =
        (int)Xil_In32(CNN_CONTROL_BASEADDR + SNN_PREDICTION_OFFSET);
    for (int class_index = 0;
         class_index < (int)SNN_CLASS_COUNT;
         ++class_index) {
        const u64 bits = cnn_read_u64(
            CNN_CONTROL_BASEADDR +
            SNN_SCORES_OFFSET +
            8U * class_index);
        memcpy(&scores[class_index], &bits, sizeof(bits));
    }
    if (prediction < 0 ||
        prediction >= (int)SNN_CLASS_COUNT) {
        xil_printf("ERROR SNN returned invalid prediction %d\r\n", prediction);
        return XST_FAILURE;
    }
    xil_printf("RESULT %d %s",
               prediction, snn_gesture_names[prediction]);
    for (int class_index = 0;
         class_index < (int)SNN_CLASS_COUNT;
         ++class_index) {
        xil_printf(" ");
        print_snn_score(scores[class_index]);
    }
    xil_printf("\r\n");
    return XST_SUCCESS;
}

int main(void)
{
    Xil_DCacheDisable();
    xil_printf("UART ready; send ping, CNN/SNN RAW|FIR|IIR, or infer-upload\r\n");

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
            if (configure_network_region(requested_network) != XST_SUCCESS) {
                xil_printf("ERROR failed to load %s %s\r\n",
                           network_type_name(requested_network),
                           network_name(requested_network));
                continue;
            }
            active_network = requested_network;
            xil_printf("OK %s %s\r\n",
                       network_type_name(active_network),
                       network_name(active_network));
            continue;
        }

        const int header_status = parse_upload_header(line);
        if (header_status == 0) {
            xil_printf("ERROR expected infer-upload <sample-count>\r\n");
            continue;
        }
        if (header_status < 0) {
            xil_printf("ERROR sample-count must be %d\r\n",
                       (int)network_input_samples(active_network));
            continue;
        }

        xil_printf("READY %d %d\r\n",
                   (int)network_input_samples(active_network),
                   (int)network_input_channels(active_network));
        u32 sample_index = 0;
        for (sample_index = 0;
             sample_index < network_input_samples(active_network);
             ++sample_index) {
            float sample[SNN_INPUT_CHANNELS];
            line_status = read_line(line, sizeof(line));
            if (line_status < 0 ||
                !parse_sample_line(
                    line,
                    sample,
                    network_input_channels(active_network))) {
                discard_samples(
                    network_input_samples(active_network) -
                    sample_index -
                    1U);
                xil_printf("ERROR invalid sample at index %d; expected %d finite values\r\n",
                           (int)sample_index,
                           (int)network_input_channels(active_network));
                break;
            }
            for (int channel = 0;
                 channel < (int)network_input_channels(active_network);
                 ++channel) {
                if (is_snn(active_network)) {
                    snn_samples[
                        sample_index * SNN_INPUT_CHANNELS + channel] =
                        sample[channel];
                } else {
                    cnn_input[
                        sample_index * raw::input_channels + channel] =
                        normalize_sample(sample[channel], channel);
                }
            }
        }
        if (sample_index != network_input_samples(active_network)) {
            continue;
        }

        xil_printf("OK upload-complete\r\n");
        const int inference_status = is_snn(active_network)
            ? run_snn_inference()
            : run_inference();
        if (inference_status != XST_SUCCESS) {
            if (!is_snn(active_network)) {
                xil_printf(
                    "ERROR CNN inference failed or returned invalid output\r\n");
            }
        }
    }
}
