#pragma once

#include "app_config.h"
#include "accelerator_io.h"
#include "dfx_loader.h"

#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"

#include <string.h>

namespace snn_raw_model {
    #include "raw/snn_imu_preproc.h"
}
#undef SNN_IMU_PREPROC_H

namespace snn_fir_model {
    #include "fir/snn_imu_preproc.h"
}
#undef SNN_IMU_PREPROC_H

namespace snn_iir_model {
    #include "iir/snn_imu_preproc.h"
}
#undef SNN_IMU_PREPROC_H

namespace snn {

static const char *gesture_names[SNN_CLASS_COUNT] = {
    "circle", "square", "triangle", "stroke", "idle"
};
static float samples[SNN_INPUT_SAMPLES * SNN_INPUT_CHANNELS];

static void store_sample(u32 sample_index, int channel, float value)
{
    samples[sample_index * SNN_INPUT_CHANNELS + channel] = value;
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

static int prepare_spikes(Network network, bool inputs_are_prefiltered)
{
    volatile u32 *spike_buffer =
        reinterpret_cast<volatile u32 *>(SNN_SPIKE_BUFFER_CPU_ADDR);
    float filtered[SNN_INPUT_SAMPLES];

    for (int channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        const float *mean;
        const float *standard_deviation;

        for (int sample = 0; sample < SNN_INPUT_SAMPLES; ++sample) {
            filtered[sample] =
                samples[sample * SNN_INPUT_CHANNELS + channel];
        }

        switch (network) {
            case Network::snn_raw:
                mean = snn_raw_model::NORM_MEAN;
                standard_deviation = snn_raw_model::NORM_STD;
                break;
            case Network::snn_fir: {
                if (!inputs_are_prefiltered) {
                    float channel_input[SNN_INPUT_SAMPLES];
                    memcpy(channel_input, filtered, sizeof(channel_input));
                    filter_channel(
                        channel_input, filtered, SNN_INPUT_SAMPLES,
                        snn_fir_model::FILT_B, 31,
                        snn_fir_model::FILT_A, 1);
                }
                mean = snn_fir_model::NORM_MEAN;
                standard_deviation = snn_fir_model::NORM_STD;
                break;
            }
            case Network::snn_iir: {
                if (!inputs_are_prefiltered) {
                    float channel_input[SNN_INPUT_SAMPLES];
                    memcpy(channel_input, filtered, sizeof(channel_input));
                    filter_channel(
                        channel_input, filtered, SNN_INPUT_SAMPLES,
                        snn_iir_model::FILT_B, 3,
                        snn_iir_model::FILT_A, 3);
                }
                mean = snn_iir_model::NORM_MEAN;
                standard_deviation = snn_iir_model::NORM_STD;
                break;
            }
            case Network::cnn_raw:
            case Network::cnn_fir:
            case Network::cnn_iir:
            case Network::none:
                return XST_FAILURE;
        }

        for (int sample = 0; sample < SNN_INPUT_SAMPLES; ++sample) {
            samples[sample * SNN_INPUT_CHANNELS + channel] =
                (filtered[sample] - mean[channel]) /
                standard_deviation[channel];
        }
    }

    float threshold;
    switch (network) {
        case Network::snn_raw:
            threshold = snn_raw_model::DELTA_THRESHOLD;
            break;
        case Network::snn_fir:
            threshold = snn_fir_model::DELTA_THRESHOLD;
            break;
        case Network::snn_iir:
            threshold = snn_iir_model::DELTA_THRESHOLD;
            break;
        case Network::cnn_raw:
        case Network::cnn_fir:
        case Network::cnn_iir:
        case Network::none:
            return XST_FAILURE;
    }

    float reference[SNN_INPUT_CHANNELS];
    for (int channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        reference[channel] = samples[channel];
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
                    samples[time_step * SNN_INPUT_CHANNELS + channel] -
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

static void print_score(int64_t score)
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

static int infer(Network network, bool inputs_are_prefiltered = false)
{
    int64_t scores[SNN_CLASS_COUNT];
    u32 timeout;

    if (dfx::configure_network(network) != XST_SUCCESS) {
        xil_printf("ERROR SNN region configuration failed\r\n");
        return XST_FAILURE;
    }
    if (prepare_spikes(network, inputs_are_prefiltered) != XST_SUCCESS) {
        xil_printf("ERROR SNN BRAM preparation failed\r\n");
        return XST_FAILURE;
    }

    accelerator::write_u64(
        NETWORK_CONTROL_BASEADDR + SNN_SPIKES_OFFSET,
        (u64)SNN_SPIKE_BUFFER_IP_ADDR
    );
    if (accelerator::read_u64(
            NETWORK_CONTROL_BASEADDR + SNN_SPIKES_OFFSET) !=
        (u64)SNN_SPIKE_BUFFER_IP_ADDR) {
        xil_printf("ERROR SNN spike pointer readback failed\r\n");
        return XST_FAILURE;
    }

    const u32 control = Xil_In32(NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET);
    Xil_Out32(
        NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET,
        (control & 0x80U) | 0x01U
    );
    for (timeout = 0; timeout < NETWORK_TIMEOUT_POLLS; ++timeout) {
        if (Xil_In32(NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET) & 0x02U) {
            break;
        }
    }
    if (timeout == NETWORK_TIMEOUT_POLLS) {
        xil_printf("ERROR SNN accelerator timed out\r\n");
        return XST_FAILURE;
    }

    const int prediction =
        (int)Xil_In32(NETWORK_CONTROL_BASEADDR + SNN_PREDICTION_OFFSET);
    for (int class_index = 0;
         class_index < (int)SNN_CLASS_COUNT;
         ++class_index) {
        const u64 bits = accelerator::read_u64(
            NETWORK_CONTROL_BASEADDR +
            SNN_SCORES_OFFSET +
            8U * class_index
        );
        memcpy(&scores[class_index], &bits, sizeof(bits));
    }
    if (prediction < 0 || prediction >= (int)SNN_CLASS_COUNT) {
        xil_printf("ERROR SNN returned invalid prediction %d\r\n", prediction);
        return XST_FAILURE;
    }

    xil_printf(
        "%s %s %d %s",
        network_type_name(network),
        network_name(network),
        prediction,
        gesture_names[prediction]
    );
    for (int class_index = 0;
         class_index < (int)SNN_CLASS_COUNT;
         ++class_index) {
        xil_printf(" ");
        print_score(scores[class_index]);
    }
    xil_printf("\r\n");
    return XST_SUCCESS;
}

}  // namespace snn
