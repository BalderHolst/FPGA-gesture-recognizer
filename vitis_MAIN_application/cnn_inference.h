#pragma once

#include "app_config.h"
#include "accelerator_io.h"

#include "xil_io.h"
#include "xstatus.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

namespace cnn_raw_model {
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

namespace cnn_fir_model {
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

namespace cnn_iir_model {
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

namespace cnn {

static_assert(
    cnn_raw_model::input_samples == cnn_fir_model::input_samples &&
    cnn_raw_model::input_samples == cnn_iir_model::input_samples &&
    cnn_raw_model::input_samples == APP_CNN_INPUT_SAMPLES,
    "CNN sample counts differ"
);
static_assert(
    cnn_raw_model::input_channels == cnn_fir_model::input_channels &&
    cnn_raw_model::input_channels == cnn_iir_model::input_channels &&
    cnn_raw_model::input_channels == APP_CNN_INPUT_CHANNELS,
    "CNN channel counts differ"
);
static_assert(
    cnn_raw_model::class_count == cnn_fir_model::class_count &&
    cnn_raw_model::class_count == cnn_iir_model::class_count &&
    cnn_raw_model::class_count == APP_CNN_CLASS_COUNT,
    "CNN class counts differ"
);

static int16_t prepared[APP_CNN_INPUT_SAMPLES * APP_CNN_INPUT_CHANNELS]
    __attribute__((aligned(64)));
static int16_t input[APP_CNN_INPUT_SAMPLES * APP_CNN_INPUT_CHANNELS]
    __attribute__((aligned(64)));
static int16_t logits[APP_CNN_CLASS_COUNT] __attribute__((aligned(64)));

static int16_t normalize_sample(
    Network network,
    float raw_value,
    int channel)
{
    float mean;
    float standard_deviation;
    switch (network) {
        case Network::cnn_raw:
            mean = cnn_raw_model::cnn_normalization_mean[channel];
            standard_deviation =
                cnn_raw_model::cnn_normalization_std[channel];
            break;
        case Network::cnn_fir:
            mean = cnn_fir_model::cnn_normalization_mean[channel];
            standard_deviation =
                cnn_fir_model::cnn_normalization_std[channel];
            break;
        case Network::cnn_iir:
            mean = cnn_iir_model::cnn_normalization_mean[channel];
            standard_deviation =
                cnn_iir_model::cnn_normalization_std[channel];
            break;
        case Network::snn_raw:
        case Network::snn_fir:
        case Network::snn_iir:
        case Network::none:
            return INT16_MIN;
    }

    const float normalized = (raw_value - mean) / standard_deviation;
    const float scaled = normalized * 256.0f;
    if (scaled >= (float)INT16_MAX) {
        return INT16_MAX;
    }
    if (scaled <= (float)INT16_MIN) {
        return INT16_MIN;
    }
    return (int16_t)(scaled + (scaled >= 0.0f ? 0.5f : -0.5f));
}

// Normalizes a filtered window and converts it to 16-bit fixed point.
static int prepare(Network network, const float *window)
{
    for (u32 sample = 0; sample < APP_CNN_INPUT_SAMPLES; ++sample) {
        for (u32 channel = 0; channel < APP_CNN_INPUT_CHANNELS; ++channel) {
            const u32 index = sample * APP_CNN_INPUT_CHANNELS + channel;
            prepared[index] =
                normalize_sample(network, window[index], (int)channel);
        }
    }
    return XST_SUCCESS;
}

// Copies the window to the buffer that the accelerator reads over AXI.
static int transfer(void)
{
    const u64 input_address = (u64)(UINTPTR)input;
    const u64 logits_address = (u64)(UINTPTR)logits;

    memcpy(input, prepared, sizeof(input));
    accelerator::write_u64(
        NETWORK_CONTROL_R_BASEADDR + CNN_INPUT_OFFSET,
        input_address
    );
    accelerator::write_u64(
        NETWORK_CONTROL_R_BASEADDR + CNN_LOGITS_OFFSET,
        logits_address
    );
    if (accelerator::read_u64(
            NETWORK_CONTROL_R_BASEADDR + CNN_INPUT_OFFSET) !=
            input_address ||
        accelerator::read_u64(
            NETWORK_CONTROL_R_BASEADDR + CNN_LOGITS_OFFSET) !=
            logits_address) {
        return XST_FAILURE;
    }
    return XST_SUCCESS;
}

// Returns the predicted class, or -1 if it does not match the class scores.
static int read_prediction(void)
{
    int predicted_from_logits = 0;
    const int returned_prediction =
        (int)Xil_In32(NETWORK_CONTROL_BASEADDR + CNN_AP_RETURN_OFFSET);
    for (int class_index = 0;
         class_index < (int)APP_CNN_CLASS_COUNT;
         ++class_index) {
        if (logits[class_index] > logits[predicted_from_logits]) {
            predicted_from_logits = class_index;
        }
    }
    return returned_prediction == predicted_from_logits
        ? returned_prediction
        : -1;
}

}  // namespace cnn
