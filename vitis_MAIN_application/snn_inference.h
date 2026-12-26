#pragma once

#include "app_config.h"
#include "accelerator_io.h"

#include "xil_io.h"
#include "xstatus.h"

// Constants exported by train_SNN/train_SNNs.ipynb, matching the weights in the IP.
namespace snn_raw_model {
    #include "raw/snn_imu_preproc.h"
}

namespace snn_fir_model {
    #include "fir/snn_imu_preproc.h"
}

namespace snn_iir_model {
    #include "iir/snn_imu_preproc.h"
}

namespace snn {

static float samples[SNN_INPUT_SAMPLES * SNN_INPUT_CHANNELS];
static u32 packed_spikes[SNN_INPUT_SAMPLES / 2U];

// Normalizes a filtered window and encodes it as spikes.
static int prepare(Network network, const float *window)
{
    for (int channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        const float *mean;
        const float *standard_deviation;

        switch (network) {
            case Network::snn_raw:
                mean = snn_raw_model::SNN_NORM_MEAN;
                standard_deviation = snn_raw_model::SNN_NORM_STD;
                break;
            case Network::snn_fir:
                mean = snn_fir_model::SNN_NORM_MEAN;
                standard_deviation = snn_fir_model::SNN_NORM_STD;
                break;
            case Network::snn_iir:
                mean = snn_iir_model::SNN_NORM_MEAN;
                standard_deviation = snn_iir_model::SNN_NORM_STD;
                break;
            case Network::cnn_raw:
            case Network::cnn_fir:
            case Network::cnn_iir:
            case Network::none:
                return XST_FAILURE;
        }

        for (int sample = 0; sample < SNN_INPUT_SAMPLES; ++sample) {
            samples[sample * SNN_INPUT_CHANNELS + channel] =
                (window[sample * SNN_INPUT_CHANNELS + channel] - mean[channel]) /
                standard_deviation[channel];
        }
    }

    float threshold;
    switch (network) {
        case Network::snn_raw:
            threshold = snn_raw_model::SNN_DELTA_THRESHOLD;
            break;
        case Network::snn_fir:
            threshold = snn_fir_model::SNN_DELTA_THRESHOLD;
            break;
        case Network::snn_iir:
            threshold = snn_iir_model::SNN_DELTA_THRESHOLD;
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
        packed_spikes[sample / 2] = packed;
    }
    return XST_SUCCESS;
}

// Copies the spikes to the BRAM that the accelerator reads over AXI.
static int transfer(void)
{
    volatile u32 *spike_buffer =
        reinterpret_cast<volatile u32 *>(SNN_SPIKE_BUFFER_CPU_ADDR);

    for (u32 word = 0; word < SNN_INPUT_SAMPLES / 2U; ++word) {
        spike_buffer[word] = packed_spikes[word];
        if (spike_buffer[word] != packed_spikes[word]) {
            return XST_FAILURE;
        }
    }
    accelerator::write_u64(
        NETWORK_CONTROL_BASEADDR + SNN_SPIKES_OFFSET,
        (u64)SNN_SPIKE_BUFFER_IP_ADDR
    );
    return accelerator::read_u64(NETWORK_CONTROL_BASEADDR + SNN_SPIKES_OFFSET) ==
            (u64)SNN_SPIKE_BUFFER_IP_ADDR
        ? XST_SUCCESS
        : XST_FAILURE;
}

// The class scores are at offset 0x40, outside the 5-bit control port of the network
// partition, so the PS can only read the prediction.
static int read_prediction(void)
{
    return (int)Xil_In32(NETWORK_CONTROL_BASEADDR + SNN_PREDICTION_OFFSET);
}

}  // namespace snn
