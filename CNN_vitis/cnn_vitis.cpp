#include "cnn_vitis.h"
#include "cnn_vitis_fused_weights.h"

constexpr int CONV1_KERNEL_SIZE =
    sizeof(cnn_conv1_fused_kernel) / sizeof(cnn_conv1_fused_kernel[0]);
constexpr int CONV1_INPUT_CHANNELS =
    sizeof(cnn_conv1_fused_kernel[0]) / sizeof(cnn_conv1_fused_kernel[0][0]);
constexpr int CONV1_FILTERS =
    sizeof(cnn_conv1_fused_kernel[0][0]) / sizeof(cnn_data_t);

constexpr int CONV2_KERNEL_SIZE =
    sizeof(cnn_conv2_fused_kernel) / sizeof(cnn_conv2_fused_kernel[0]);
constexpr int CONV2_INPUT_CHANNELS =
    sizeof(cnn_conv2_fused_kernel[0]) / sizeof(cnn_conv2_fused_kernel[0][0]);
constexpr int CONV2_FILTERS =
    sizeof(cnn_conv2_fused_kernel[0][0]) / sizeof(cnn_data_t);

constexpr int CONV3_KERNEL_SIZE =
    sizeof(cnn_conv3_fused_kernel) / sizeof(cnn_conv3_fused_kernel[0]);
constexpr int CONV3_INPUT_CHANNELS =
    sizeof(cnn_conv3_fused_kernel[0]) / sizeof(cnn_conv3_fused_kernel[0][0]);
constexpr int CONV3_FILTERS =
    sizeof(cnn_conv3_fused_kernel[0][0]) / sizeof(cnn_data_t);

constexpr int DENSE_INPUTS =
    sizeof(cnn_classifier_fused_kernel) / sizeof(cnn_classifier_fused_kernel[0]);
constexpr int DENSE_CLASSES =
    sizeof(cnn_classifier_fused_kernel[0]) / sizeof(cnn_data_t);

constexpr int POOL1_LENGTH = CNN_INPUT_SAMPLES / CNN_POOL1_SIZE;
constexpr int POOL2_LENGTH = POOL1_LENGTH / CNN_POOL2_SIZE;
constexpr int CONV1_PAD_LEFT = (CONV1_KERNEL_SIZE - 1) / 2;
constexpr int CONV2_PAD_LEFT = (CONV2_KERNEL_SIZE - 1) / 2;
constexpr int CONV3_PAD_LEFT = (CONV3_KERNEL_SIZE - 1) / 2;
using cnn_recip_t = ap_ufixed<24, 1, AP_RND, AP_WRAP>;
static const cnn_recip_t POOL2_RECIPROCAL =
    cnn_recip_t(1.0 / POOL2_LENGTH);

static_assert(CONV1_INPUT_CHANNELS == CNN_INPUT_CHANNELS,
              "conv1 weights do not match exported input channels");
static_assert(CONV2_INPUT_CHANNELS == CONV1_FILTERS,
              "conv2 weights do not match conv1 filters");
static_assert(CONV3_INPUT_CHANNELS == CONV2_FILTERS,
              "conv3 weights do not match conv2 filters");
static_assert(DENSE_INPUTS == CONV3_FILTERS,
              "classifier weights do not match conv3 filters");
static_assert(DENSE_CLASSES == CNN_CLASS_COUNT,
              "classifier weights do not match exported classes");
static_assert(POOL1_LENGTH > 0 && POOL2_LENGTH > 0,
              "pooling sizes exceed the input sequence length");

static void conv1_relu(
    const cnn_data_t input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS],
    cnn_data_t output[CNN_INPUT_SAMPLES][CONV1_FILTERS]
) {
#pragma HLS INLINE off
    for (int sample = 0; sample < CNN_INPUT_SAMPLES; ++sample) {
#pragma HLS UNROLL off
        for (int out_channel = 0; out_channel < CONV1_FILTERS; ++out_channel) {
            cnn_acc_t sum = cnn_acc_t(cnn_conv1_fused_bias[out_channel]);
#pragma HLS UNROLL off
            for (int kernel = 0; kernel < CONV1_KERNEL_SIZE; ++kernel) {
#pragma HLS UNROLL off
                const int input_sample = sample + kernel - CONV1_PAD_LEFT;
                for (int in_channel = 0; in_channel < CNN_INPUT_CHANNELS; ++in_channel) {
#pragma HLS PIPELINE II=1
                    const cnn_data_t sample_value =
                        input_sample >= 0 && input_sample < CNN_INPUT_SAMPLES
                            ? input[input_sample * CNN_INPUT_CHANNELS + in_channel]
                            : cnn_data_t(0);
                    const cnn_data_t weight =
                        cnn_conv1_fused_kernel[kernel][in_channel][out_channel];
                    sum += sample_value * weight;
                }
            }
            const cnn_data_t value = cnn_data_t(sum);
            output[sample][out_channel] = value > 0 ? value : cnn_data_t(0);
        }
    }
}

static void max_pool1(
    const cnn_data_t input[CNN_INPUT_SAMPLES][CONV1_FILTERS],
    cnn_data_t output[POOL1_LENGTH][CONV1_FILTERS]
) {
#pragma HLS INLINE off
    for (int sample = 0; sample < POOL1_LENGTH; ++sample) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
        for (int channel = 0; channel < CONV1_FILTERS; ++channel) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
            cnn_data_t maximum = input[sample * CNN_POOL1_SIZE][channel];
            for (int offset = 1; offset < CNN_POOL1_SIZE; ++offset) {
                const cnn_data_t value =
                    input[sample * CNN_POOL1_SIZE + offset][channel];
                if (value > maximum) {
                    maximum = value;
                }
            }
            output[sample][channel] = maximum;
        }
    }
}

static void conv2_relu(
    const cnn_data_t input[POOL1_LENGTH][CONV2_INPUT_CHANNELS],
    cnn_data_t output[POOL1_LENGTH][CONV2_FILTERS]
) {
#pragma HLS INLINE off
    for (int sample = 0; sample < POOL1_LENGTH; ++sample) {
#pragma HLS UNROLL off
        for (int out_channel = 0; out_channel < CONV2_FILTERS; ++out_channel) {
            cnn_acc_t sum = cnn_acc_t(cnn_conv2_fused_bias[out_channel]);
#pragma HLS UNROLL off
            for (int kernel = 0; kernel < CONV2_KERNEL_SIZE; ++kernel) {
#pragma HLS UNROLL off
                const int input_sample = sample + kernel - CONV2_PAD_LEFT;
                for (int in_channel = 0; in_channel < CONV2_INPUT_CHANNELS; ++in_channel) {
#pragma HLS PIPELINE II=1
                    const cnn_data_t sample_value =
                        input_sample >= 0 && input_sample < POOL1_LENGTH
                            ? input[input_sample][in_channel]
                            : cnn_data_t(0);
                    const cnn_data_t weight =
                        cnn_conv2_fused_kernel[kernel][in_channel][out_channel];
                    sum += sample_value * weight;
                }
            }
            const cnn_data_t value = cnn_data_t(sum);
            output[sample][out_channel] = value > 0 ? value : cnn_data_t(0);
        }
    }
}

static void max_pool2(
    const cnn_data_t input[POOL1_LENGTH][CONV2_FILTERS],
    cnn_data_t output[POOL2_LENGTH][CONV2_FILTERS]
) {
#pragma HLS INLINE off
    for (int sample = 0; sample < POOL2_LENGTH; ++sample) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
        for (int channel = 0; channel < CONV2_FILTERS; ++channel) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
            cnn_data_t maximum = input[sample * CNN_POOL2_SIZE][channel];
            for (int offset = 1; offset < CNN_POOL2_SIZE; ++offset) {
                const cnn_data_t value =
                    input[sample * CNN_POOL2_SIZE + offset][channel];
                if (value > maximum) {
                    maximum = value;
                }
            }
            output[sample][channel] = maximum;
        }
    }
}

static void conv3_relu(
    const cnn_data_t input[POOL2_LENGTH][CONV3_INPUT_CHANNELS],
    cnn_data_t output[POOL2_LENGTH][CONV3_FILTERS]
) {
#pragma HLS INLINE off
    for (int sample = 0; sample < POOL2_LENGTH; ++sample) {
#pragma HLS UNROLL off
        for (int out_channel = 0; out_channel < CONV3_FILTERS; ++out_channel) {
#pragma HLS UNROLL off
            cnn_acc_t sum = cnn_acc_t(cnn_conv3_fused_bias[out_channel]);
            for (int kernel = 0; kernel < CONV3_KERNEL_SIZE; ++kernel) {
#pragma HLS UNROLL off
                const int input_sample = sample + kernel - CONV3_PAD_LEFT;
                for (int in_channel = 0; in_channel < CONV3_INPUT_CHANNELS; ++in_channel) {
#pragma HLS PIPELINE II=1
                    const cnn_data_t sample_value =
                        input_sample >= 0 && input_sample < POOL2_LENGTH
                            ? input[input_sample][in_channel]
                            : cnn_data_t(0);
                    const cnn_data_t weight =
                        cnn_conv3_fused_kernel[kernel][in_channel][out_channel];
                    sum += sample_value * weight;
                }
            }
            const cnn_data_t value = cnn_data_t(sum);
            output[sample][out_channel] = value > 0 ? value : cnn_data_t(0);
        }
    }
}

static void global_average_pool(
    const cnn_data_t input[POOL2_LENGTH][CONV3_FILTERS],
    cnn_data_t features[CONV3_FILTERS]
) {
#pragma HLS INLINE off
    for (int channel = 0; channel < CONV3_FILTERS; ++channel) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
        cnn_acc_t sum = 0;
        for (int sample = 0; sample < POOL2_LENGTH; ++sample) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
            sum += input[sample][channel];
        }
        features[channel] = cnn_data_t(sum * POOL2_RECIPROCAL);
    }
}

static void dense_classifier(
    const cnn_data_t features[DENSE_INPUTS],
    cnn_data_t logits[DENSE_CLASSES]
) {
#pragma HLS INLINE off
    constexpr int ACCUMULATOR_LANES = 4;
    for (int class_index = 0; class_index < DENSE_CLASSES; ++class_index) {
#pragma HLS UNROLL off
        cnn_acc_t partial_sums[ACCUMULATOR_LANES] = {};
#pragma HLS ARRAY_PARTITION variable=partial_sums complete
#pragma HLS PIPELINE II=1
        for (int feature = 0; feature < DENSE_INPUTS; ++feature) {
            const cnn_data_t weight =
                cnn_classifier_fused_kernel[feature][class_index];
            const int lane = feature % ACCUMULATOR_LANES;
            partial_sums[lane] += features[feature] * weight;
        }
        const cnn_acc_t pair0 =
            cnn_acc_t(partial_sums[0] + partial_sums[1]);
        const cnn_acc_t pair1 =
            cnn_acc_t(partial_sums[2] + partial_sums[3]);
        const cnn_acc_t sum = cnn_acc_t(
            cnn_classifier_fused_bias[class_index] + pair0 + pair1);
        logits[class_index] = cnn_data_t(sum);
    }
}

static int argmax_class(const cnn_data_t logits[DENSE_CLASSES]) {
#pragma HLS INLINE off
    int predicted_class = 0;
    for (int class_index = 1; class_index < DENSE_CLASSES; ++class_index) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
        if (logits[class_index] > logits[predicted_class]) {
            predicted_class = class_index;
        }
    }
    return predicted_class;
}

int hls_network(
    const cnn_data_t input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS],
    cnn_data_t logits[CNN_CLASS_COUNT]
) {
#pragma HLS INTERFACE m_axi port=input offset=slave bundle=gmem_in depth=(CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS)
#pragma HLS INTERFACE m_axi port=logits offset=slave bundle=gmem_out depth=CNN_CLASS_COUNT
#pragma HLS INTERFACE s_axilite port=return bundle=control

    cnn_data_t conv1_output[CNN_INPUT_SAMPLES][CONV1_FILTERS];
    cnn_data_t pool1_output[POOL1_LENGTH][CONV1_FILTERS];
    cnn_data_t conv2_output[POOL1_LENGTH][CONV2_FILTERS];
    cnn_data_t pool2_output[POOL2_LENGTH][CONV2_FILTERS];
    cnn_data_t conv3_output[POOL2_LENGTH][CONV3_FILTERS];
    cnn_data_t features[DENSE_INPUTS];
    cnn_data_t input_local[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS];
    cnn_data_t logits_local[DENSE_CLASSES];

    for (int index = 0; index < CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS; ++index) {
#pragma HLS PIPELINE II=1
        input_local[index] = input[index];
    }

    conv1_relu(input_local, conv1_output);
    max_pool1(conv1_output, pool1_output);
    conv2_relu(pool1_output, conv2_output);
    max_pool2(conv2_output, pool2_output);
    conv3_relu(pool2_output, conv3_output);
    global_average_pool(conv3_output, features);
    dense_classifier(features, logits_local);
    const int predicted_class = argmax_class(logits_local);

    for (int class_index = 0; class_index < DENSE_CLASSES; ++class_index) {
#pragma HLS PIPELINE off
#pragma HLS UNROLL off
        logits[class_index] = logits_local[class_index];
    }

    return predicted_class;
}
