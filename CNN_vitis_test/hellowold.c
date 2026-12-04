#include "xparameters.h"
#include "xil_cache.h"
#include "xil_printf.h"
#include "xstatus.h"
#include "xil_types.h"
#include "xcnn_vitis.h"
#include "gesture_cnn_1d_network.h"
#include "gesture_cnn_1d_normalization.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(XPAR_XCNN_VITIS_0_BASEADDR)
#define CNN_BASEADDR XPAR_XCNN_VITIS_0_BASEADDR
#elif defined(XPAR_CNN_VITIS_0_BASEADDR)
#define CNN_BASEADDR XPAR_CNN_VITIS_0_BASEADDR
#else
#error "CNN base address not found; check xparameters.h for the cnn_vitis IP"
#endif

#define CNN_TIMEOUT_POLLS 100000000U
#define CNN_LOGIT_CANARY INT16_MIN
#define UART_LINE_CAPACITY 160U

#if CNN_INPUT_SAMPLES != CNN_NORM_INPUT_SAMPLES || \
    CNN_INPUT_CHANNELS != CNN_NORM_CHANNEL_COUNT || \
    CNN_CLASS_COUNT != CNN_NORM_CLASS_COUNT
#error "CNN network and normalization dimensions must match"
#endif

static int16_t cnn_input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS]
    __attribute__((aligned(64)));
static int16_t cnn_logits[CNN_CLASS_COUNT] __attribute__((aligned(64)));

static int read_line(char *buffer, size_t capacity)
{
    size_t length = 0;
    int overflow = 0;

    for (;;) {
        const char character = (char)inbyte();
        if (character == '\r') {
            continue;
        }
        if (character == '\n') {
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

static int run_inference(XCnn_vitis *cnn)
{
    u32 timeout;
    int predicted_from_logits = 0;
    int returned_prediction;

    for (int i = 0; i < CNN_CLASS_COUNT; ++i) {
        cnn_logits[i] = CNN_LOGIT_CANARY;
    }

    XCnn_vitis_Start(cnn);
    for (timeout = 0; timeout < CNN_TIMEOUT_POLLS; ++timeout) {
        if (XCnn_vitis_IsDone(cnn)) {
            break;
        }
    }
    if (timeout == CNN_TIMEOUT_POLLS) {
        return XST_FAILURE;
    }

    returned_prediction = (int)XCnn_vitis_Get_return(cnn);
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
    XCnn_vitis cnn;
    const u64 input_address = (u64)(UINTPTR)cnn_input;
    const u64 logits_address = (u64)(UINTPTR)cnn_logits;

    Xil_DCacheDisable();
    if (XCnn_vitis_Initialize(&cnn, CNN_BASEADDR) != XST_SUCCESS) {
        xil_printf("ERROR CNN driver initialization failed\r\n");
        return XST_FAILURE;
    }

    XCnn_vitis_Set_input_r(&cnn, input_address);
    XCnn_vitis_Set_logits(&cnn, logits_address);
    if (XCnn_vitis_Get_input_r(&cnn) != input_address ||
        XCnn_vitis_Get_logits(&cnn) != logits_address) {
        xil_printf("ERROR CNN buffer addresses were not accepted\r\n");
        return XST_FAILURE;
    }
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
        if (run_inference(&cnn) != XST_SUCCESS) {
            xil_printf("ERROR CNN inference failed or returned invalid output\r\n");
        }
    }
}
